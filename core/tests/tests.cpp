#include <algorithm>
#include <cstdio>
#include <set>

#include "dplc/camp.hpp"
#include "dplc/config.hpp"
#include "dplc/placement.hpp"
#include "dplc/report.hpp"
#include "dplc/sim.hpp"
#include "test_main.hpp"

using namespace dplc;

namespace {

// Test map (world units):
//
//   N1 (20000,20000) Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬Ã¢â€â‚¬ N2 (60000,20000)      safe northern detour
//   Ã¢â€â€š                                 Ã¢â€â€š
//   S (0,0) Ã¢â€â‚¬Ã¢â€â‚¬ A (20000,0) Ã¢â€â‚¬Ã¢â€â‚¬ B bridge (40000,0) Ã¢â€â‚¬Ã¢â€â‚¬ C (60000,0) Ã¢â€â‚¬Ã¢â€â‚¬ D (80000,0)
//                              Ã¢â€â€š
//                         lair (40000,-10000)   raiders zone centred on B
RoadGraph makeGraph() {
    RoadGraph g;
    g.addNode({"sanctuary", "Sanctuary", NodeKind::Settlement, {0, 0}, 0.0, "", ""});
    g.addNode({"a", "Junction A", NodeKind::Junction, {20000, 0}, 0.0, "", ""});
    g.addNode({"bridge", "Old Bridge", NodeKind::Bridge, {40000, 0}, 0.0, "", ""});
    g.addNode({"c", "Junction C", NodeKind::Junction, {60000, 0}, 0.0, "", ""});
    g.addNode({"depot", "Depot", NodeKind::Settlement, {80000, 0}, 0.0, "", ""});
    g.addNode({"n1", "North 1", NodeKind::Junction, {20000, 20000}, 0.0, "", ""});
    g.addNode({"n2", "North 2", NodeKind::Junction, {60000, 20000}, 0.0, "", ""});
    g.addNode({"lair", "Raider Camp", NodeKind::Lair, {40000, -10000}, 0.0, "", "raiders"});
    g.addEdge("sanctuary", "a", RoadKind::Street);
    g.addEdge("a", "bridge", RoadKind::Street);
    g.addEdge("bridge", "c", RoadKind::Street);
    g.addEdge("c", "depot", RoadKind::Street);
    g.addEdge("a", "n1", RoadKind::Street);
    g.addEdge("n1", "n2", RoadKind::Street);
    g.addEdge("n2", "c", RoadKind::Street);
    g.addEdge("bridge", "lair", RoadKind::Dirt);
    return g;
}

InfluenceZone raiderZone() {
    InfluenceZone z;
    z.id = "bridge_raiders";
    z.faction = "raiders";
    z.center = {40000, 0};
    z.radius = 15000;
    z.strength = 4.0;
    return z;
}

Cargo someCargo(std::uint32_t ammo = 500, std::uint32_t rifles = 4) {
    Cargo c;
    c.add({0x0001F278, CargoCategory::Ammo, 0.1f, ammo});      // ammo
    c.add({0x0004F46A, CargoCategory::Weapons, 10.0f, rifles}); // rifles
    return c;
}

DispatchOrder order(const std::string& from, const std::string& to, Cargo cargo) {
    DispatchOrder o;
    o.label = "test";
    o.originId = from;
    o.destinationId = to;
    o.carrier = CarrierKind::Brahmin;
    o.carrierCount = 1;
    o.escortPower = 5.0;
    o.cargo = std::move(cargo);
    return o;
}

bool sameState(const LogisticsSim& a, const LogisticsSim& b) {
    if (a.caravans().size() != b.caravans().size()) return false;
    if (std::fabs(a.now() - b.now()) > 1e-9) return false;
    for (std::size_t i = 0; i < a.caravans().size(); ++i) {
        const auto& x = a.caravans()[i];
        const auto& y = b.caravans()[i];
        if (x.id != y.id || x.stepIndex != y.stepIndex || std::fabs(x.progress - y.progress) > 1e-6 ||
            x.state != y.state || x.cargo.totalCount() != y.cargo.totalCount())
            return false;
    }
    return a.stats().delivered == b.stats().delivered && a.stats().raided == b.stats().raided &&
           a.loot().size() == b.loot().size();
}

}  // namespace

// ------------------------------------------------------------------ graph

TEST(graph_rejects_bad_edges) {
    RoadGraph g = makeGraph();
    CHECK(g.addEdge("a", "nowhere", RoadKind::Street) == kInvalidEdge);
    CHECK(g.addEdge("a", "a", RoadKind::Street) == kInvalidEdge);
    CHECK(g.addNode({"a", "dup", NodeKind::Junction, {}, 0.0, "", ""}) == kInvalidNode);
}

// Papyrus strings are case-insensitive: "sanctuary" typed in the console can reach
// the plugin as "Sanctuary" if the game already holds that string.
TEST(node_and_zone_ids_ignore_case) {
    RoadGraph g = makeGraph();
    CHECK(g.find("Sanctuary") == g.find("sanctuary"));
    CHECK(g.find("DEPOT") == g.find("depot"));
    CHECK(g.find("Sanctuary") != kInvalidNode);
    CHECK(g.node(g.find("BRIDGE")).id == "bridge");  // stored id keeps its spelling
    CHECK(g.addNode({"A", "dup", NodeKind::Junction, {}, 0.0, "", ""}) == kInvalidNode);
    CHECK(g.addEdge("Sanctuary", "N1", RoadKind::Street) != kInvalidEdge);

    Balance b;
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    CHECK(sim.dispatch(order("Sanctuary", "Depot", someCargo())));
    CHECK(sim.addCheckpoint("Bridge", 1.0).has_value());
    CHECK(sim.setZoneModifier("Bridge_Raiders", 0.0));
}

// A convoy crate finds its settlement (nearest settlement node); its destination
// menu lists every other settlement, in file order.
TEST(crate_finds_settlement_and_lists_destinations) {
    RoadGraph g = makeGraph();  // settlements: sanctuary (0,0), depot (80000,0)
    const NodeIndex sanctuary = g.find("sanctuary");
    const NodeIndex depot = g.find("depot");
    CHECK(g.nearestNode({1500, -800}, NodeKind::Settlement) == sanctuary);
    CHECK(g.nearestNode({70000, 0}, NodeKind::Settlement) == depot);

    CHECK(g.destinationsFrom(sanctuary) == std::vector<NodeIndex>{depot});
    CHECK(g.destinationsFrom(depot) == std::vector<NodeIndex>{sanctuary});
    const std::vector<NodeIndex> both{sanctuary, depot};
    CHECK(g.destinationsFrom(kInvalidNode) == both);       // crate outside any settlement
    CHECK(g.destinationsFrom(g.find("bridge")) == both);   // not a settlement: nothing skipped

    g.addNode({"farm", "Farm", NodeKind::Settlement, {40000, 20000}, 0.0, "", "", "Fallout4.esm|0x1"});
    const std::vector<NodeIndex> others{sanctuary, g.find("farm")};
    CHECK(g.destinationsFrom(depot) == others);            // a new settlement just appears

    RoadGraph lone;
    lone.addNode({"home", "", NodeKind::Settlement, {0, 0}, 0.0, "", ""});
    CHECK(lone.destinationsFrom(lone.find("home")).empty());
}

TEST(route_without_risk_takes_the_short_road) {
    RoadGraph g = makeGraph();
    Balance b;
    auto speed = [&](RoadKind r) { return b.speed(r); };
    auto route = g.findRoute(g.find("sanctuary"), g.find("depot"), speed, nullptr);
    CHECK(route.has_value());
    CHECK(route->steps.size() == 4);
    CHECK_NEAR(route->totalLength, 80000.0, 1e-6);
}

TEST(route_avoids_danger_when_detour_is_worth_it) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.6;
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();

    auto safe = sim.planRoute("sanctuary", "depot", CarrierKind::Brahmin);
    CHECK(safe.has_value());
    bool usesBridge = false;
    for (const auto& s : safe->steps) usesBridge |= g.node(s.to).id == "bridge";
    CHECK(!usesBridge);

    b.riskAversion = 0.0;  // reckless commander
    auto reckless = sim.planRoute("sanctuary", "depot", CarrierKind::Brahmin);
    usesBridge = false;
    for (const auto& s : reckless->steps) usesBridge |= g.node(s.to).id == "bridge";
    CHECK(usesBridge);
}

TEST(articulation_points_find_true_chokepoints) {
    RoadGraph g = makeGraph();
    auto cuts = g.articulationPoints();
    // The bridge is NOT a chokepoint for the main road (northern detour exists),
    // but it is the only way to the lair. Sanctuary->a and c->depot are cut nodes.
    auto has = [&](const char* id) {
        for (auto n : cuts)
            if (g.node(n).id == id) return true;
        return false;
    };
    CHECK(has("a"));
    CHECK(has("c"));
    CHECK(has("bridge"));  // cut vertex because of the lair spur
    CHECK(!has("n1"));
    CHECK(!has("sanctuary"));

    RoadGraph line;
    line.addNode({"x", "", NodeKind::Junction, {0, 0}, 0.0, "", ""});
    line.addNode({"y", "", NodeKind::Bridge, {1, 0}, 0.0, "", ""});
    line.addNode({"z", "", NodeKind::Junction, {2, 0}, 0.0, "", ""});
    line.addEdge("x", "y", RoadKind::Street);
    line.addEdge("y", "z", RoadKind::Street);
    auto lineCuts = line.articulationPoints();
    CHECK(lineCuts.size() == 1 && line.node(lineCuts[0]).id == "y");
}

// ------------------------------------------------------------------ threat

TEST(falloff_shape) {
    CHECK_NEAR(ThreatMap::falloff(0, 100), 1.0, 1e-12);
    CHECK_NEAR(ThreatMap::falloff(50, 100), 1.0, 1e-12);
    CHECK_NEAR(ThreatMap::falloff(75, 100), 0.5, 1e-12);
    CHECK_NEAR(ThreatMap::falloff(100, 100), 0.0, 1e-12);
    CHECK_NEAR(ThreatMap::falloff(500, 100), 0.0, 1e-12);
}

TEST(checkpoint_lowers_threat) {
    RoadGraph g = makeGraph();
    Balance b;
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();

    EdgeIndex abEdge = kInvalidEdge;
    for (EdgeIndex e : g.edgesAt(g.find("a")))
        if (g.edge(e).other(g.find("a")) == g.find("bridge")) abEdge = e;
    const double before = sim.threat().edgeThreat(abEdge);
    CHECK_NEAR(before, 4.0, 1e-9);
    CHECK(sim.threat().edgeIndex(abEdge) == 4);

    auto cp = sim.addCheckpoint("bridge", 1.0);
    CHECK(cp.has_value());
    CHECK(!sim.addCheckpoint("bridge", 1.0).has_value());  // one per node
    const double after = sim.threat().edgeThreat(abEdge);
    CHECK(after < before);

    CHECK(sim.removeCheckpoint(*cp));
    CHECK_NEAR(sim.threat().edgeThreat(abEdge), before, 1e-9);
}

TEST(zone_modifier_clears_threat) {
    RoadGraph g = makeGraph();
    Balance b;
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    CHECK(sim.setZoneModifier("bridge_raiders", 0.0));
    for (EdgeIndex e = 0; e < g.edgeCount(); ++e) CHECK_NEAR(sim.threat().edgeThreat(e), 0.0, 1e-12);
    CHECK(!sim.setZoneModifier("nope", 0.5));
}

// ------------------------------------------------------------------ war layer

namespace {

EdgeIndex edgeBetween(const RoadGraph& g, const char* a, const char* b) {
    for (EdgeIndex e = 0; e < g.edgeCount(); ++e)
        if (g.edge(e).other(g.find(a)) == g.find(b)) return e;
    return kInvalidEdge;
}

// No random counterattacks unless a test asks for them.
Balance quietBalance() {
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    // The older tests read the attack's word at once, as if always seen; the rule that
    // an unseen attack is told late has its own test (attack_word_needs_eyes).
    b.unseenWarningHours = 1e6;
    return b;
}

InfluenceZone gunnerZone(const char* id, Vec2 center) {
    InfluenceZone z;
    z.id = id;
    z.faction = "gunners";
    z.center = center;
    z.radius = 15000;
    z.strength = 4.0;
    return z;
}

}  // namespace

TEST(cleared_lair_is_no_mans_land) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.returnTroops(30.0);
    const EdgeIndex abEdge = edgeBetween(g, "a", "bridge");
    const double before = sim.threat().edgeThreat(abEdge);
    CHECK(before > 0.0);

    // The player cleared it himself: nobody holds it, the roads are quiet.
    CHECK(sim.lairEmptied("lair"));
    CHECK(!sim.lairEmptied("lair"));
    CHECK(sim.threat().zones()[0].vacant && !sim.threat().zones()[0].playerHeld);
    CHECK_NEAR(sim.threat().edgeThreat(abEdge), 0.0, 1e-12);
    CHECK(sim.vacantLairs() == std::vector<std::string>{"lair"});
    CHECK(warReport(sim).find("NO MAN'S LAND") != std::string::npos);

    // Saved and loaded, it stays no man's land.
    ByteWriter w;
    sim.save(w);
    LogisticsSim back(g, b);
    back.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.threat().zones()[0].vacant);
    CHECK_NEAR(back.threat().edgeThreat(abEdge), 0.0, 1e-12);

    // Left alone, the game respawns the old owner.
    CHECK(back.vacantRetaken("lair"));
    CHECK(!back.threat().zones()[0].vacant && !back.threat().zones()[0].playerHeld);
    CHECK_NEAR(back.threat().edgeThreat(abEdge), before, 1e-9);

    // An assault order walks in without a battle; the men stay as the garrison.
    using K = LogisticsSim::OrderKind;
    const auto targets = sim.orderTargets(K::Assault, g.node(g.find("sanctuary")).pos);
    CHECK(std::find(targets.begin(), targets.end(), "bridge_raiders") != targets.end());
    sim.drainEvents();
    const auto id = sim.sendOrder(K::Assault, "bridge_raiders", 10.0, 0.0, BattlePlan::Frontal);
    CHECK(id && *id == 0 && sim.battles().empty());
    const auto& z = sim.threat().zones()[0];
    CHECK(z.playerHeld && !z.vacant && std::abs(z.garrison - 10.0) < 1e-9);
    CHECK_NEAR(sim.manpower(), 20.0, 1e-9);
    bool occupied = false;
    for (const auto& e : sim.drainEvents()) occupied |= e.type == EventType::ZoneTaken && e.note == "occupied";
    CHECK(occupied);

    // Sectors without a lair node: by their Location, by area, or never.
    auto zone = [](const char* id, const char* faction, Vec2 c, double strength) {
        InfluenceZone z2;
        z2.id = id;
        z2.faction = faction;
        z2.center = c;
        z2.radius = 5000;
        z2.strength = strength;
        return z2;
    };
    LogisticsSim places(g, b);
    places.threat().zones().push_back(raiderZone());
    InfluenceZone hospital = zone("hospital", "ghouls", {40000, 40000}, 3.0);
    hospital.location = "Fallout4.esm|0x00012345";
    InfluenceZone town = zone("town", "ghouls", {-40000, 40000}, 3.0);
    town.location = "Fallout4.esm|0x00012346";
    town.clearByArea = true;
    InfluenceZone wild = zone("wild", "ghouls", {40000, -40000}, 3.0);  // no Location
    InfluenceZone claws = zone("claws", "deathclaws", {-40000, -40000}, 5.0);
    claws.location = "Fallout4.esm|0x00012347";
    for (const auto& z2 : {hospital, town, wild, claws}) places.threat().zones().push_back(z2);
    places.threat().rebuild();
    CHECK(places.zoneClearMethod(0) == 3 && places.zoneClearMethod(1) == 1 && places.zoneClearMethod(2) == 2);
    CHECK(places.zoneClearMethod(3) == 0 && places.zoneClearMethod(4) == 0);  // nothing to tell by; roamers
    CHECK(!places.zoneEmptied(3) && !places.zoneEmptied(4));
    CHECK(places.zoneEmptied(1) && places.zoneEmptied(2));
    CHECK((places.vacantZones() == std::vector<int>{1, 2}));
    CHECK(places.zoneRetaken(2) && !places.zoneRetaken(2));
    CHECK(places.vacantZones() == std::vector<int>{1});

    // A faction the game does not set against the player is left out.
    LogisticsSim calm(g, b);
    calm.threat().zones().push_back(raiderZone());
    calm.threat().rebuild();
    calm.setFactionPeaceful("raiders", true);
    CHECK_NEAR(calm.threat().edgeThreat(abEdge), 0.0, 1e-12);
    CHECK(warReport(calm).find("Raiders") == std::string::npos);
    calm.setFactionPeaceful("raiders", false);
    CHECK_NEAR(calm.threat().edgeThreat(abEdge), before, 1e-9);

    // Synths in the field follow the Institute: out while the player is one of them.
    LogisticsSim synths(g, b);
    synths.threat().zones().push_back(zone("hagen", "synths", {0, 0}, 3.0));
    synths.threat().rebuild();
    synths.setFactionStanding("institute", FactionStanding::Neutral);
    CHECK(synths.threat().zones()[0].activity == 1.0);
    synths.setFactionStanding("institute", FactionStanding::Friendly);
    CHECK(synths.threat().zones()[0].activity == 0.0);
    synths.setFactionStanding("institute", FactionStanding::Hostile);
    CHECK(synths.threat().zones()[0].activity == 1.0);
    // a faction's own seat falls with it at once; its troops in the field linger
    LogisticsSim seat(g, b);
    InfluenceZone cit = zone("cit", "institute", {0, 0}, 4.0);
    cit.home = true;
    seat.threat().zones() = {cit, zone("post", "institute", {20000, 0}, 3.0)};
    seat.threat().rebuild();
    seat.setFactionStanding("institute", FactionStanding::Hostile);
    CHECK(seat.threat().zones()[0].activity == 1.0);
    seat.setFactionStanding("institute", FactionStanding::Destroyed);
    CHECK(seat.threat().zones()[0].activity == 0.0);
    CHECK(seat.threat().zones()[1].activity > 0.0);
}

TEST(cleared_lair_is_held_until_retaken) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    const EdgeIndex abEdge = edgeBetween(g, "a", "bridge");
    const double before = sim.threat().edgeThreat(abEdge);
    CHECK(before > 0.0);

    CHECK(!sim.lairCleared("sanctuary"));  // not a lair
    CHECK(!sim.lairCleared("nowhere"));
    CHECK(sim.zoneOfLair(g.find("lair")) == 0);  // no "zone": nearest raider zone covering it
    CHECK(sim.lairCleared("lair"));
    CHECK(!sim.lairCleared("lair"));  // already ours
    const auto& z = sim.threat().zones()[0];
    CHECK(z.playerHeld);
    CHECK_NEAR(sim.threat().edgeThreat(abEdge), before * b.doctrine("raiders").residual, 1e-9);
    auto ev = sim.drainEvents();
    CHECK(ev.size() == 1 && ev[0].type == EventType::ZoneTaken && ev[0].zone == 0 && !ev[0].flag);

    sim.advance(24.0 * 60);  // no timer: still ours two months later
    CHECK(sim.threat().zones()[0].playerHeld);
    sim.drainEvents();  // morning reports meanwhile

    // The game respawned the lair: the raiders attack; nobody defends, so it falls.
    CHECK(sim.lairRespawned("lair"));
    CHECK(!sim.lairRespawned("lair"));  // one attack at a time
    ev = sim.drainEvents();
    CHECK(ev.size() == 1 && ev[0].type == EventType::ZoneAttacked);
    CHECK_NEAR(ev[0].holdHours, b.zoneHoldHours, 1e-9);
    CHECK_NEAR(ev[0].winChance, 0.0, 1e-12);  // no garrison, no checkpoint
    sim.advance(b.zoneHoldHours + 0.5);
    CHECK(!sim.threat().zones()[0].playerHeld);
    CHECK_NEAR(sim.threat().edgeThreat(abEdge), before, 1e-9);
    bool lost = false, battleLost = false;
    for (const auto& e : sim.drainEvents()) {  // the attack was fought as a battle
        lost |= e.type == EventType::ZoneLost && !e.flag;
        battleLost |= e.type == EventType::BattleEnded && e.outcome == BattleOutcome::Lost;
    }
    CHECK(lost && battleLost);

    // With a garrison in it, a respawn is stragglers the
    // garrison cleans out: swept again, no counterattack.
    LogisticsSim held(g, b);
    held.threat().zones().push_back(raiderZone());
    held.threat().rebuild();
    CHECK(held.lairCleared("lair"));
    held.returnTroops(10.0);
    CHECK_NEAR(held.assignGarrison(0, 4.0), 4.0, 1e-9);
    held.drainEvents();
    CHECK(held.lairFoundRespawned("lair") == 1);
    CHECK(held.threat().zones()[0].sweepPending && !held.threat().zones()[0].underAttack);
    for (const auto& e : held.drainEvents()) CHECK(e.type != EventType::ZoneAttacked);
    CHECK(held.lairSwept("lair") && held.threat().zones()[0].playerHeld);
    CHECK_NEAR(held.assignGarrison(0, -4.0), -4.0, 1e-9);
    CHECK(held.lairFoundRespawned("lair") == 2 && held.threat().zones()[0].underAttack);  // empty: retaken
}

TEST(lair_zone_from_roads_json_wins) {
    RoadGraph g;
    g.addNode({"camp", "Camp", NodeKind::Lair, {40000, -10000}, 0.0, "", "raiders", "", "far_zone"});
    Balance b;
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    InfluenceZone far = raiderZone();
    far.id = "far_zone";
    far.center = {900000, 900000};
    sim.threat().zones().push_back(far);
    CHECK(sim.zoneOfLair(g.find("camp")) == 1);

    RoadGraph g2;
    g2.addNode({"camp", "Camp", NodeKind::Lair, {40000, -10000}, 0.0, "", "raiders", "", "missing"});
    LogisticsSim sim2(g2, b);
    sim2.threat().zones().push_back(raiderZone());
    CHECK(sim2.zoneOfLair(g2.find("camp")) == -1);  // a typo in "zone" is not guessed around
}

TEST(gunners_retreat_in_order_or_rout) {
    RoadGraph g;
    g.addNode({"hq", "Gunner HQ", NodeKind::Lair, {0, 0}, 0.0, "", "gunners", "", "front"});
    Balance b = quietBalance();
    const Doctrine& d = b.doctrine("gunners");

    // Orderly retreat: part of the strength regroups in the nearest gunner sector.
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(gunnerZone("front", {0, 0}));
    sim.threat().zones().push_back(gunnerZone("rear", {60000, 0}));
    sim.threat().zones().push_back(gunnerZone("far", {200000, 0}));
    CHECK(sim.lairCleared("hq"));
    const auto& zs = sim.threat().zones();
    CHECK_NEAR(zs[0].modifier, d.residual, 1e-12);
    CHECK_NEAR(zs[1].modifier, 1.0 + d.retreatShare, 1e-12);  // same strength: +share
    CHECK_NEAR(zs[2].modifier, 1.0, 1e-12);
    CHECK(sim.drainEvents()[0].flag == false);

    // Decisive defeat: rout, stragglers for strayDays, nothing regroups.
    LogisticsSim routed(g, b);
    routed.threat().zones().push_back(gunnerZone("front", {0, 0}));
    routed.threat().zones().push_back(gunnerZone("rear", {60000, 0}));
    CHECK(routed.lairCleared("hq", true));
    CHECK(routed.drainEvents()[0].flag);
    CHECK_NEAR(routed.threat().zones()[0].modifier, d.routResidual, 1e-12);
    CHECK_NEAR(routed.threat().zones()[1].modifier, 1.0, 1e-12);
    routed.advance(b.strayDays * 24.0 + 1.0);
    CHECK_NEAR(routed.threat().zones()[0].modifier, d.residual, 1e-12);

    // Raiders never rout or regroup: they scatter.
    RoadGraph rg = makeGraph();
    LogisticsSim raiders(rg, b);
    raiders.threat().zones().push_back(raiderZone());
    CHECK(raiders.lairCleared("lair", true));
    CHECK(!raiders.drainEvents()[0].flag);
}

TEST(frontline_is_next_to_enemy_sectors) {
    RoadGraph g;
    g.addNode({"hq", "Gunner HQ", NodeKind::Lair, {0, 0}, 0.0, "", "gunners", "", "front"});
    g.addNode({"camp", "Camp", NodeKind::Lair, {500000, 0}, 0.0, "", "raiders", "", "deep"});
    Balance b = quietBalance();
    b.frontlineGap = 8000;
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(gunnerZone("front", {0, 0}));
    sim.threat().zones().push_back(gunnerZone("rear", {35000, 0}));  // edges 5000 apart
    InfluenceZone deep = raiderZone();
    deep.id = "deep";
    deep.center = {500000, 0};
    sim.threat().zones().push_back(deep);
    CHECK(!sim.isFrontline(0));  // not ours yet
    CHECK(sim.lairCleared("hq"));
    CHECK(sim.isFrontline(0));
    CHECK(sim.lairCleared("camp"));
    CHECK(!sim.isFrontline(2));  // nothing hostile within reach
}

TEST(counterattacks_hit_the_frontline_more) {
    RoadGraph g;
    g.addNode({"hq", "Gunner HQ", NodeKind::Lair, {0, 0}, 0.0, "", "gunners", "", "front"});
    g.addNode({"camp", "Camp", NodeKind::Lair, {500000, 0}, 0.0, "", "gunners", "", "deep"});
    Balance b;
    b.rearAttackFactor = 0.2;
    b.unseenWarningHours = 1e6;  // the word at once: this counts attacks, not who saw them
    LogisticsSim sim(g, b, 7);
    sim.threat().zones().push_back(gunnerZone("front", {0, 0}));
    sim.threat().zones().push_back(gunnerZone("enemy", {35000, 0}));
    sim.threat().zones().push_back(gunnerZone("deep", {500000, 0}));
    sim.lairCleared("hq", true);  // routed: no regrouping to skew the test
    sim.lairCleared("camp", true);
    sim.advance(b.strayDays * 24.0 + 1.0);  // the stragglers are gone
    sim.drainEvents();

    int front = 0, rear = 0;
    for (int hour = 0; hour < 400 * 24; ++hour) {
        sim.advance(1.0);  // answer each attack before its deadline
        for (const auto& e : sim.drainEvents()) {
            if (e.type != EventType::ZoneAttacked) continue;
            (e.zone == 0 ? front : rear) += 1;
            sim.resolveZoneBattle(e.zone, true, 0.0);  // keep both sectors ours
        }
    }
    CHECK(front > 0 && rear > 0);
    CHECK(front > rear * 2);
}

TEST(defend_withdraw_and_garrisons) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.manpowerPerSettlementDay = 1.0;
    LogisticsSim sim(g, b, 3);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();

    sim.setRecruitment(5, 1.0);  // 5 settlements x 1/day x (1 + 1)
    sim.advance(24.0);
    CHECK_NEAR(sim.manpower(), 10.0, 1e-9);
    CHECK_NEAR(sim.assignGarrison(0, 4.0), 0.0, 1e-12);  // not ours yet
    CHECK(sim.lairCleared("lair"));
    CHECK_NEAR(sim.assignGarrison(0, 4.0), 4.0, 1e-12);
    CHECK_NEAR(sim.manpower(), 6.0, 1e-9);
    CHECK(sim.addCheckpoint("bridge", 1.0).has_value());

    // Withdraw: sector and checkpoint lost, garrison back in the pool.
    CHECK(sim.lairRespawned("lair"));
    sim.drainEvents();
    CHECK(sim.withdrawZone(0));
    CHECK(!sim.threat().zones()[0].playerHeld);
    CHECK(sim.threat().checkpoints().empty());
    CHECK_NEAR(sim.manpower(), 10.0, 1e-9);
    bool cpLost = false, lost = false;
    for (const auto& e : sim.drainEvents()) {
        cpLost |= e.type == EventType::CheckpointLost && e.node == g.find("bridge");
        lost |= e.type == EventType::ZoneLost && e.flag;
    }
    CHECK(cpLost && lost);

    // Defend in person: no auto-resolve past the deadline; the 3D fight decides.
    CHECK(sim.lairCleared("lair"));
    sim.assignGarrison(0, 6.0);
    CHECK(sim.lairRespawned("lair"));
    CHECK(sim.playerDefendsZone(0));
    sim.advance(b.zoneHoldHours * 3);
    CHECK(sim.threat().zones()[0].underAttack);
    CHECK(sim.resolveZoneBattle(0, true, 2.0));
    CHECK(sim.threat().zones()[0].playerHeld);
    CHECK_NEAR(sim.threat().zones()[0].garrison, 4.0, 1e-9);
    CHECK(!sim.resolveZoneBattle(0, true, 0.0));  // no battle any more

    // A strong garrison usually holds on its own.
    Balance strong = quietBalance();
    int held = 0;
    for (std::uint64_t seed = 1; seed <= 40; ++seed) {
        LogisticsSim s(g, strong, seed);
        s.threat().zones().push_back(raiderZone());
        s.returnTroops(100.0);
        s.lairCleared("lair");
        s.assignGarrison(0, 100.0);
        s.lairRespawned("lair");
        s.advance(strong.zoneHoldHours + 1.0);
        held += s.threat().zones()[0].playerHeld ? 1 : 0;
    }
    CHECK(held >= 30);
}

// Restoring a place we hold: one thing at a time while its materials are on hand, in order
// (flags, boards, lamps, paintings); nothing while it is not ours; C.H.A.S.E. sends what the
// next things need from the reserve; a convoy of his with scrap wood counts; saved and loaded.
TEST(places_are_restored_with_materials_brought_by_convoy) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.ambushPerHour = {0, 0, 0, 0, 0, 0};
    b.restoreRunHours = 1e6;  // no convoy of C.H.A.S.E. until the last part of the test
    LogisticsSim sim(g, b, 5);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    Site plaza;
    plaza.id = "plaza";
    plaza.name = "Plaza";
    plaza.pos = {40000, 2000};
    sim.sites().push_back(plaza);
    sim.setRestoreTotals("plaza", RestoreStatue, 1);
    sim.setRestoreTotals("plaza", RestoreBoards, 2);
    sim.setRestoreTotals("nowhere", RestoreLamp, 3);  // no such site: never held
    CHECK(!sim.restoreHeld("plaza"));
    sim.addRestoreMaterials("plaza", MatCloth, 5.0);
    sim.advance(3.0);
    CHECK(sim.restoredCount("plaza", RestoreStatue) == 0);  // not ours: no crew
    CHECK(sim.lairCleared("lair"));
    CHECK(sim.restoreHeld("plaza"));
    CHECK(!sim.restoreHeld("nowhere"));
    sim.drainEvents();
    sim.advance(b.restoreHoursPerItem + 0.1);
    CHECK(sim.restoredCount("plaza", RestoreStatue) == 1);
    bool told = false;
    for (const auto& e : sim.drainEvents())
        told |= e.type == EventType::Restored && e.note == "plaza" && e.round == RestoreStatue && e.ours == 1.0;
    CHECK(told);
    // boards need wood 8 + steel 2 each: one board's worth, one board
    sim.addRestoreMaterials("plaza", MatWood, 8.0);
    sim.addRestoreMaterials("plaza", MatSteel, 2.0);
    sim.advance(b.restoreHoursPerItem * 3);
    CHECK(sim.restoredCount("plaza", RestoreBoards) == 1);
    CHECK(sim.restorePlace("plaza")->waiting);  // the second board waits for materials
    CHECK(sim.nextRestoreKind(*sim.restorePlace("plaza")) == RestoreBoards);

    // saved and loaded: what is back and what is on hand stay
    sim.addRestoreMaterials("plaza", MatWood, 3.0);
    ByteWriter w;
    sim.save(w);
    LogisticsSim back(g, b, 6);
    back.threat().zones().push_back(raiderZone());
    back.sites().push_back(plaza);
    back.setRestoreTotals("plaza", RestoreStatue, 1);
    back.setRestoreTotals("plaza", RestoreBoards, 2);
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.restoredCount("plaza", RestoreStatue) == 1 && back.restoredCount("plaza", RestoreBoards) == 1);
    CHECK_NEAR(back.restorePlace("plaza")->stock[MatWood], 3.0, 1e-9);
    CHECK_NEAR(back.materialsReserve()[MatWood], sim.materialsReserve()[MatWood], 1e-9);

    // C.H.A.S.E. sends a convoy from Sanctuary with what is missing, and it arrives
    Balance runs = b;
    runs.restoreRunHours = 6.0;
    LogisticsSim ship(g, runs, 7);
    ship.threat().zones().push_back(raiderZone());
    ship.threat().rebuild();
    ship.sites().push_back(plaza);
    ship.setOwnedSettlements({"sanctuary"});
    ship.returnTroops(20.0);
    ship.setRestoreTotals("plaza", RestoreBoards, 2);
    CHECK(ship.lairCleared("lair"));
    const double woodBefore = ship.materialsReserve()[MatWood];
    ship.advance(0.5);
    bool sent = false;
    for (const auto& c : ship.caravans()) sent |= c.materialsRun && c.restoreSite == "plaza";
    CHECK(sent);
    CHECK(ship.restoreMaterialsOnTheWay("plaza") > 0.0);
    CHECK(ship.materialsReserve()[MatWood] < woodBefore);
    bool arrived = false, handed = false;
    for (int h = 0; h < 48 && !arrived; ++h) {
        ship.advance(1.0);
        for (const auto& e : ship.drainEvents()) {
            arrived |= e.type == EventType::MaterialsArrived && e.note == "plaza" && e.flag;
            handed |= e.type == EventType::Delivered || e.type == EventType::Cancelled;
        }
    }
    CHECK(arrived);
    CHECK(!handed);  // no cargo to hand to a workbench: the game layer is not told to
    for (int h = 0; h < 6; ++h) ship.advance(1.0);
    CHECK(ship.restoredCount("plaza", RestoreBoards) >= 1);

    // a convoy of his unloading scrap wood next to the place: the crew gets it
    LogisticsSim mine(g, b, 8);
    mine.threat().zones().push_back(raiderZone());
    mine.threat().rebuild();
    mine.sites().push_back(plaza);
    mine.setRestoreTotals("plaza", RestorePainting, 1);
    CHECK(mine.lairCleared("lair"));
    Cargo wood;
    wood.add({b.materialItems[MatWood], CargoCategory::Materials, 1.0f, 5});
    CHECK(mine.dispatch(order("sanctuary", "bridge", wood)));
    bool got = false;
    for (int h = 0; h < 48 && !got; ++h) {
        mine.advance(1.0);
        for (const auto& e : mine.drainEvents()) got |= e.type == EventType::MaterialsArrived && !e.flag;
    }
    CHECK(got);
    for (int h = 0; h < 3; ++h) mine.advance(1.0);
    CHECK(mine.restoredCount("plaza", RestorePainting) == 1);
}

// The player's word to a crew (v40): a thing ordered first is done next, whatever its kind; a
// thing skipped is left (and the place counts as done when only skipped things are left) until
// wanted again; debris costs no materials and comes before the floors; each thing is back by
// itself, saved and loaded so; a save that only counted (v39) gives the first ones back.
TEST(crew_follows_the_players_orders_thing_by_thing) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.ambushPerHour = {0, 0, 0, 0, 0, 0};
    b.restoreRunHours = 1e6;
    LogisticsSim sim(g, b, 5);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    Site plaza;
    plaza.id = "plaza";
    plaza.name = "Plaza";
    plaza.pos = {40000, 2000};
    sim.sites().push_back(plaza);
    sim.setRestoreTotals("plaza", RestoreBoards, 2);
    sim.setRestoreTotals("plaza", RestorePainting, 3);
    sim.setRestoreTotals("plaza", RestoreDebris, 1);
    CHECK(sim.lairCleared("lair"));
    const RestorePlace& p = *sim.restorePlace("plaza");
    // the crew's own order: debris first, then boards
    CHECK(sim.nextRestoreItem(p) == (RestoreItemId{RestoreDebris, 0}));
    // the third painting first, then the second board
    CHECK(sim.orderRestore("plaza", {RestoreBoards, 1}, RestoreOrder::First));
    CHECK(sim.orderRestore("plaza", {RestorePainting, 2}, RestoreOrder::First));
    CHECK(!sim.orderRestore("plaza", {RestorePainting, 3}, RestoreOrder::First));  // no such thing
    CHECK(!sim.orderRestore("elsewhere", {RestorePainting, 0}, RestoreOrder::First));
    CHECK(sim.nextRestoreItem(p) == (RestoreItemId{RestorePainting, 2}));
    sim.addRestoreMaterials("plaza", MatWood, 100.0);
    sim.addRestoreMaterials("plaza", MatSteel, 100.0);
    sim.advance(b.restoreHoursPerItem + 0.05);
    CHECK(sim.restoredItem("plaza", RestorePainting, 2));
    CHECK(!sim.restoredItem("plaza", RestorePainting, 0));
    CHECK(sim.restoredCount("plaza", RestorePainting) == 1);
    CHECK(sim.nextRestoreItem(p) == (RestoreItemId{RestoreBoards, 1}));
    // the first board and the first two paintings left
    CHECK(sim.orderRestore("plaza", {RestoreBoards, 0}, RestoreOrder::Skip));
    CHECK(sim.orderRestore("plaza", {RestorePainting, 0}, RestoreOrder::Skip));
    CHECK(sim.orderRestore("plaza", {RestorePainting, 1}, RestoreOrder::Skip));
    const double debrisWood = p.stock[MatWood];
    sim.advance(b.restoreHoursPerItem * 3 + 0.1);
    CHECK(sim.restoredItem("plaza", RestoreBoards, 1));
    CHECK(sim.restoredItem("plaza", RestoreDebris, 0));
    CHECK(!sim.restoredItem("plaza", RestoreBoards, 0));
    CHECK_NEAR(p.stock[MatWood], debrisWood - 8.0, 1e-9);  // the board took wood, the debris none
    CHECK(sim.nextRestoreKind(p) < 0);  // only skipped things left: nothing to do
    // saved and loaded: thing by thing, orders kept
    ByteWriter w;
    sim.save(w);
    LogisticsSim back(g, b, 6);
    back.threat().zones().push_back(raiderZone());
    back.sites().push_back(plaza);
    back.setRestoreTotals("plaza", RestoreBoards, 2);
    back.setRestoreTotals("plaza", RestorePainting, 3);
    back.setRestoreTotals("plaza", RestoreDebris, 1);
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.restoredItem("plaza", RestorePainting, 2) && !back.restoredItem("plaza", RestorePainting, 0));
    CHECK(back.restoredItem("plaza", RestoreBoards, 1) && !back.restoredItem("plaza", RestoreBoards, 0));
    CHECK(back.restoredCount("plaza", RestoreBoards) == 1);
    CHECK(back.restorePlace("plaza")->isSkipped(RestorePainting, 1));
    // wanted again: the crew goes on with it
    CHECK(back.orderRestore("plaza", {RestorePainting, 1}, RestoreOrder::Unskip));
    CHECK(back.nextRestoreItem(*back.restorePlace("plaza")) == (RestoreItemId{RestorePainting, 1}));
    CHECK(back.orderRestore("plaza", {RestoreBoards, 0}, RestoreOrder::First));  // First also unskips
    CHECK(back.nextRestoreItem(*back.restorePlace("plaza")) == (RestoreItemId{RestoreBoards, 0}));
    // a thing the game will not let us change: left, and no longer counted back
    CHECK(back.restoreCannotFix("plaza", {RestoreBoards, 1}));
    CHECK(!back.restoredItem("plaza", RestoreBoards, 1) && back.restoredCount("plaza", RestoreBoards) == 0);
    CHECK(back.restorePlace("plaza")->isSkipped(RestoreBoards, 1));
    CHECK(back.restoreCannotFix("plaza", {RestoreBoards, 0}));  // also off the "first" list
    CHECK(!back.restoreCannotFix("plaza", {RestoreBoards, 0}));  // nothing more to change
    CHECK(back.nextRestoreItem(*back.restorePlace("plaza")) == (RestoreItemId{RestorePainting, 1}));
    CHECK(!back.restoreCannotFix("plaza", {RestoreBoards, 5}) && !back.restoreCannotFix("nowhere", {RestoreBoards, 0}));
    // a place known only by counts (as saves before v40): the first ones are back
    RestorePlace old;
    old.total[RestoreLamp] = 4;
    old.done[RestoreLamp] = 2;
    LogisticsSim::syncRestoreItems(old);
    CHECK(old.isBack(RestoreLamp, 0) && old.isBack(RestoreLamp, 1) && !old.isBack(RestoreLamp, 2));
    CHECK(old.done[RestoreLamp] == 2);
}

// restore.json's v40 kinds: debris is a swap with nothing put in its place (cleanForm 0 is
// allowed for it only, and only with the game's ref named); broken fittings swap for a twin.
TEST(restore_json_reads_debris_and_fittings) {
    const std::string text = R"({"flags":[
        {"ref":"0x00012345","cleanForm":"0x00000000","x":1,"y":2,"z":3,"swap":true,"kind":"debris","siteId":"s"},
        {"ref":"0x00012346","cleanForm":"0x00054321","x":1,"y":2,"z":3,"swap":true,"kind":"furniture","siteId":"s"},
        {"ref":"0x00000000","cleanForm":"0x00000000","x":1,"y":2,"z":3,"swap":true,"kind":"debris","siteId":"s"},
        {"ref":"0x00012347","cleanForm":"0x00000000","x":1,"y":2,"z":3,"swap":true,"kind":"painting","siteId":"s"},
        {"ref":"0x00000000","cleanForm":"0x000711B5","x":1,"y":2,"z":3,"swap":false,"kind":"debris","siteId":"s"},
        {"ref":"0x00000000","cleanForm":"0x00054321","x":1,"y":2,"z":3,"swap":false,"cover":true,"kind":"furniture","siteId":"s"}]})";
    std::vector<FlagSwapEntry> out;
    ConfigReport rep;
    CHECK(loadFlags(text, out, rep));
    CHECK(out.size() == 4);  // debris with no ref and a painting with no clean form refused
    CHECK(out[0].restoreKind == RestoreDebris && out[0].cleanForm == 0u && out[0].swap);
    CHECK(out[1].restoreKind == RestoreFurniture && out[1].cleanForm == 0x54321u);
    // covers: a worn rug laid over a room's debris stains, an intact twin over a precombined broken fitting
    CHECK(out[2].restoreKind == RestoreDebris && out[2].cleanForm == 0x711B5u && !out[2].swap && out[2].ref == 0u);
    CHECK(out[3].restoreKind == RestoreFurniture && out[3].cover && !out[3].swap && out[3].ref == 0u);
    CHECK(rep.errors.size() == 2);
}

// interiors.json: a site's doors and cells; a door into a cell with no pieces is dropped.
TEST(interiors_json_loads_doors_and_cells) {
    const std::string text = R"({"sites":{"school":{"doors":[
        {"x":100,"y":200,"z":5,"facing":90,"cell":"000379C6","in":[-10,20,30,0]},
        {"x":1,"y":2,"z":3,"facing":0,"cell":"00000BAD","in":[0,0,0,0]}],
      "cells":{"000379C6":{"edid":"EastBostonPrep01","name":"East Boston Prep01","box":[-3584,0,-63,1280,4096,2560],
                           "refs":2500},
               "00000BAD":{"edid":"Bare","name":"Bare","box":[0,0,0,1,1,1],"refs":0}},
      "outside":{"refs":941,"lod":["terrain\\commonwealth\\commonwealth.4.4.0.btr"],
                 "box":[0,0,0,10,10,10]}},
      "fields":{"doors":[],"cells":{},"outside":{"refs":0,"lod":["terrain\\commonwealth\\commonwealth.4.0.0.btr"],"box":[0,0,0,1,1,1]}},
      "empty":{"doors":[],"cells":{}}}})";
    std::unordered_map<std::string, SiteInteriors> out;
    ConfigReport rep;
    CHECK(loadInteriors(text, out, rep));
    CHECK(out.count("school") == 1 && out.count("empty") == 0);
    CHECK(out.count("fields") == 1 && out["fields"].cells.empty() && out["fields"].outsideLod.size() == 1);  // outside only
    CHECK(out["school"].outside.pieces == 941 && out["school"].outsideLod.size() == 1);
    CHECK_NEAR(out["school"].outside.box[3], 10.0, 1e-9);
    const auto& s = out["school"];
    CHECK(s.cells.size() == 1 && s.cells[0].form == 0x379C6u && s.cells[0].pieces == 2500);
    CHECK(s.doors.size() == 1 && s.doors[0].cell == 0x379C6u);
    CHECK_NEAR(s.doors[0].in.y, 20.0, 1e-9);
    CHECK_NEAR(s.cells[0].box[4], 4096.0, 1e-9);
}

// interiors/<site>.json: the pieces of a site's outside and rooms, each its model's own .nif where
// the game places it; a row with a model out of the list is dropped, scale defaults to 1.
TEST(site_scene_reads_pieces_by_model) {
    const std::string text = R"({"models":["Architecture\\Wall01.nif","SetDressing\\Desk01.nif"],
      "outside":[[0,100,200,30,0,0,1.571],[1,1,2,3,0.1,0,0,1.5],[7,0,0,0,0,0,0]],
      "cells":{"000379C6":[[1,-5,6,7,0,0,3.142]],"0000BEEF":[]},
      "stuck":{"outside":[[100,200,30,12],[1,2]],"cells":{"000379C6":[[-5,6,7,4]]}}})";
    SiteScene scene;
    ConfigReport rep;
    CHECK(loadSiteScene(text, scene, rep));
    CHECK(scene.models.size() == 2);
    CHECK(scene.outside.size() == 2 && rep.warnings.size() == 1);  // model 7 is not in the list
    CHECK(scene.outside[0].model == 0u && scene.outside[1].model == 1u);
    CHECK_NEAR(scene.outside[0].rz, 1.571, 1e-9);
    CHECK_NEAR(scene.outside[0].scale, 1.0, 1e-9);
    CHECK_NEAR(scene.outside[1].scale, 1.5, 1e-9);
    CHECK(scene.cells.size() == 1 && scene.cell(0x379C6u) && scene.cell(0x379C6u)->size() == 1);
    CHECK(scene.cell(0xBEEFu) == nullptr);
    CHECK_NEAR((*scene.cell(0x379C6u))[0].x, -5.0, 1e-9);
    // the damage nothing can cover, in groups (a short row dropped)
    CHECK(scene.stuckOutside.size() == 1 && scene.stuckOutside[0].pieces == 12);
    CHECK(scene.stuck(0x379C6u) && scene.stuck(0x379C6u)->size() == 1 && (*scene.stuck(0x379C6u))[0].pieces == 4);
    CHECK(scene.stuck(0xBEEFu) == nullptr);
}

TEST(automatic_garrison_moves_are_reported) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    auto moves = [](LogisticsSim& s) {
        std::vector<SimEvent> out;
        for (auto& e : s.drainEvents())
            if (e.type == EventType::GarrisonMoved) out.push_back(e);
        return out;
    };
    LogisticsSim sim(g, b, 3);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.returnTroops(20.0);
    CHECK(sim.lairCleared("lair"));
    sim.assignGarrison(0, 6.0);
    sim.drainEvents();

    // Off: nothing moves, nothing is said.
    sim.advance(2.0);
    CHECK(moves(sim).empty());
    CHECK_NEAR(sim.threat().zones()[0].garrison, 6.0, 1e-9);

    // On, no enemy left near it (a rear sector keeps 2): 4 men go back, and it is said.
    sim.setAutoGarrison(true);
    sim.advance(1.0);
    const auto m = moves(sim);
    CHECK(m.size() == 1);
    if (!m.empty()) {
        CHECK(m[0].zone == 0);
        CHECK_NEAR(m[0].ours, -4.0, 1e-9);
        CHECK_NEAR(m[0].holdHours, 2.0, 1e-9);
        CHECK(!m[0].flag);
        CHECK(m[0].note.find("rear") != std::string::npos);
    }
    CHECK_NEAR(sim.threat().zones()[0].garrison, 2.0, 1e-9);

    // Settled: no more moves, no more lines.
    sim.advance(3.0);
    CHECK(moves(sim).empty());
}

TEST(an_attack_where_the_player_is_waits_for_him) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.awaitPlayerTicks = 3;
    auto ongoing = [](const LogisticsSim& s) {
        int n = 0;
        for (const auto& bt : s.battles())
            if (bt.outcome == BattleOutcome::Ongoing && bt.kind == BattleKind::ZoneDefense) ++n;
        return n;
    };
    auto held = [&](std::uint64_t seed) {
        auto s = std::make_unique<LogisticsSim>(g, b, seed);
        s->threat().zones().push_back(raiderZone());
        s->threat().rebuild();
        s->returnTroops(20.0);
        s->lairCleared("lair");
        s->assignGarrison(0, 6.0);
        return s;
    };

    // Asleep in the sector: a jump of many hours, and they wait at the gate.
    auto sim = held(3);
    const Vec2 there = sim->threat().zones()[0].center;
    sim->setPlayerSpot(there, true);
    CHECK(sim->lairRespawned("lair"));
    CHECK(sim->zoneAttackAtHand() < 0);  // not here yet
    CHECK(!sim->attackAtHand());
    sim->advance(b.zoneHoldHours * 8.0);
    CHECK(sim->threat().zones()[0].underAttack);
    CHECK(sim->threat().zones()[0].playerHeld);
    CHECK(ongoing(*sim) == 0);
    CHECK(sim->zoneAttackAtHand() == 0);
    std::string where;
    CHECK(sim->attackAtHand(&where));
    CHECK(!where.empty());
    // He stays and does not come out: after awaitPlayerTicks ticks the garrison fights it.
    for (int t = 0; t < b.awaitPlayerTicks; ++t) sim->notePlayerTick();
    sim->advance(0.5);
    CHECK(sim->zoneAttackAtHand() < 0);
    CHECK(ongoing(*sim) == 1 || !sim->threat().zones()[0].underAttack);

    // Away from it: fought at once, as before.
    auto away = held(3);
    away->setPlayerSpot({-200000.0, 0.0}, true);
    CHECK(away->lairRespawned("lair"));
    away->advance(b.zoneHoldHours + 0.5);
    CHECK(away->zoneAttackAtHand() < 0);
    CHECK(ongoing(*away) == 1 || !away->threat().zones()[0].underAttack);

    // Inside the place's own Location (an interior): he is there too.
    auto inside = held(3);
    inside->setPlayerSpot({-200000.0, 0.0}, false);
    inside->setPlayerInsideZone(0);
    CHECK(inside->lairRespawned("lair"));
    inside->advance(b.zoneHoldHours * 4.0);
    CHECK(inside->zoneAttackAtHand() == 0);
    CHECK(ongoing(*inside) == 0);

    // He fights it, then walks off having killed half: the rest come on, no more waiting.
    const double before = inside->zoneAttackers(0);
    CHECK(before > 0.0);
    CHECK(inside->playerDefendsZone(0));
    CHECK(inside->playerLeavesZoneDefense(0, -1.0));  // a load mid-fight: they wait again, unharmed
    CHECK(inside->zoneAttackAtHand() == 0);
    CHECK_NEAR(inside->zoneAttackers(0), before, 1e-9);
    CHECK(inside->playerDefendsZone(0));
    CHECK(inside->zoneAttackAtHand() < 0);
    CHECK(inside->playerLeavesZoneDefense(0, 0.5));
    CHECK_NEAR(inside->zoneAttackers(0), before * 0.5, before * 0.05 + 1e-9);
    inside->advance(0.5);
    CHECK(inside->zoneAttackAtHand() < 0);
    CHECK(ongoing(*inside) == 1 || !inside->threat().zones()[0].underAttack);
}

TEST(war_state_survives_save_load) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim a(g, b, 5);
    a.threat().zones().push_back(raiderZone());
    a.threat().rebuild();
    a.setRecruitment(3, 0.5);
    a.advance(48.0);
    a.lairCleared("lair");
    a.assignGarrison(0, 2.0);
    a.lairRespawned("lair");

    ByteWriter w;
    a.save(w);
    LogisticsSim restored(g, b, 99);
    restored.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(restored.load(r));
    CHECK(r.atEnd());
    const auto& x = a.threat().zones()[0];
    const auto& y = restored.threat().zones()[0];
    CHECK(y.playerHeld && y.underAttack);
    CHECK_NEAR(y.garrison, x.garrison, 1e-12);
    CHECK_NEAR(y.attackDeadline, x.attackDeadline, 1e-12);
    CHECK_NEAR(y.attackPower, x.attackPower, 1e-12);
    CHECK_NEAR(restored.manpower(), a.manpower(), 1e-12);
    a.advance(24.0);
    restored.advance(24.0);
    CHECK_NEAR(restored.manpower(), a.manpower(), 1e-12);
}

namespace {

// A save of the given old version with one zone and nothing else.
ByteWriter oldSave(std::uint32_t version, double modifier, double clearedUntil) {
    ByteWriter w;
    w.u32(LogisticsSim::kSaveMagic);
    w.u32(version);
    w.u64(7);       // rng
    w.f64(100.0);   // now
    w.u32(3);       // next caravan id
    w.u32(1);       // next checkpoint id
    for (int i = 0; i < 4; ++i) w.u32(0);
    for (int i = 0; i < 3; ++i) w.f64(0.0);
    w.u32(1);       // zones
    w.str("bridge_raiders");
    w.f64(modifier);
    if (version == 2) w.f64(clearedUntil);
    w.u32(0);       // checkpoints
    w.u32(0);       // caravans
    w.u32(0);       // loot
    return w;
}

}  // namespace

TEST(escort_power_from_people_level_progress_and_gear) {
    Balance b;
    EscortSpec none;
    CHECK_NEAR(escortPower(b, none), 0.0, 1e-12);
    EscortSpec kitOnly;
    kitOnly.gear = 500.0;  // a crate of rifles with nobody to carry them
    CHECK_NEAR(escortPower(b, kitOnly), 0.0, 1e-12);

    EscortSpec mm;
    mm.minutemen = 2;
    mm.playerLevel = 10;
    const double base = escortPower(b, mm);
    CHECK_NEAR(base, 2 * (b.escortSoldierPower + b.escortPerLevel * 10), 1e-9);
    mm.progressBonus = 1.0;
    CHECK_NEAR(escortPower(b, mm), base * (1.0 + b.escortProgressBonus), 1e-9);
    mm.progressBonus = 0.0;
    mm.playerLevel = 30;
    CHECK(escortPower(b, mm) > base);  // stronger with the player's level

    EscortSpec synth;
    synth.synths = 2;
    synth.playerLevel = 30;
    synth.progressBonus = 1.0;  // Minutemen progress does not help synths
    CHECK_NEAR(escortPower(b, synth), 2 * (b.escortSynthPower + b.escortPerLevel * 30), 1e-9);

    EscortSpec kit = mm;
    kit.gear = 10.0;
    CHECK_NEAR(escortPower(b, kit), escortPower(b, mm) + 10.0, 1e-9);
    kit.gear = 1000.0;  // capped per person
    CHECK_NEAR(escortPower(b, kit), escortPower(b, mm) + 2 * b.escortGearCap, 1e-9);

    EscortSpec settlers;
    settlers.settlers = 1;
    settlers.settlerGear = 1000.0;
    CHECK_NEAR(escortPower(b, settlers), b.escortSettlerPower + b.escortPerLevel * 0.5 + b.escortGearCap, 1e-9);
}

TEST(escort_morale_by_kind_mixing_and_gear) {
    Balance b;
    EscortSpec synths;
    synths.synths = 3;
    CHECK_NEAR(escortMorale(b, synths), 100.0, 1e-12);  // no fear

    EscortSpec mm;
    mm.minutemen = 2;
    CHECK_NEAR(escortMorale(b, mm), b.moraleMinutemen, 1e-9);
    mm.progressBonus = 1.0;
    CHECK_NEAR(escortMorale(b, mm), b.moraleMinutemen + b.moraleProgressBonus, 1e-9);
    EscortSpec mixed = mm;
    mixed.synths = 2;  // Minutemen do not trust synths
    CHECK_NEAR(escortMorale(b, mixed), escortMorale(b, mm) - b.moraleMixedPenalty, 1e-9);

    EscortSpec settlers;
    settlers.settlers = 2;
    CHECK_NEAR(escortMorale(b, settlers), b.moraleSettler, 1e-9);
    settlers.gear = 1000.0;  // well armed: braver, up to the bonus
    CHECK_NEAR(escortMorale(b, settlers), b.moraleSettler + b.moraleGearBonus, 1e-9);

    CHECK_NEAR(moraleFactor(50.0), 1.0, 1e-12);
    CHECK(moraleFactor(90.0) > 1.0 && moraleFactor(10.0) < 1.0);
}

TEST(synth_pool_and_morale_ride_with_the_caravan) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.riskAversion = 0.0;
    b.synthPerDay = 2.0;
    LogisticsSim sim(g, b);
    sim.advance(24.0);
    CHECK_NEAR(sim.synths(), 0.0, 1e-12);  // not the Director: no production
    sim.setSynthProduction(true);
    sim.advance(24.0);
    CHECK_NEAR(sim.synths(), 2.0, 1e-9);

    DispatchOrder o = order("sanctuary", "depot", someCargo());
    o.escortSynths = 5.0;  // only 2 exist
    o.morale = 100.0;
    auto r = sim.dispatch(o);
    CHECK(r);
    CHECK_NEAR(sim.caravan(r.id)->escortSynths, 2.0, 1e-9);
    CHECK_NEAR(sim.caravan(r.id)->escortPower, o.escortPower * moraleFactor(100.0), 1e-9);
    CHECK_NEAR(sim.synths(), 0.0, 1e-9);

    ByteWriter w;
    sim.save(w);
    LogisticsSim restored(g, b);
    ByteReader rd(w.data());
    CHECK(restored.load(rd));
    CHECK_NEAR(restored.caravan(r.id)->escortSynths, 2.0, 1e-9);
    CHECK_NEAR(restored.caravan(r.id)->morale, 100.0, 1e-12);
    restored.advance(24.0);  // production survives the save too
    CHECK(restored.synths() > 1.9);

    CHECK(sim.cancel(r.id));
    CHECK_NEAR(sim.synths(), 2.0, 1e-9);
}

TEST(low_morale_escort_routs_when_raided) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.riskAversion = 0.0;
    for (auto& a : b.ambushPerHour) a = 50.0;  // ambushed as soon as there is any threat
    b.ambushPerHour[0] = 0.0;
    b.attackPerStrength = 1e7;                 // and always beaten
    for (double morale : {80.0, 10.0}) {
        LogisticsSim sim(g, b, 4);
        sim.threat().zones().push_back(raiderZone());
        sim.threat().rebuild();
        sim.returnTroops(10.0);
        DispatchOrder o = order("sanctuary", "depot", someCargo());
        o.escortTroops = 10.0;
        o.morale = morale;
        CHECK(sim.dispatch(o));
        sim.advance(48.0);
        bool raided = false, routed = false;
        for (const auto& e : sim.drainEvents()) {
            if (e.type != EventType::Raided) continue;
            raided = true;
            routed = e.flag;
        }
        CHECK(raided);
        CHECK(routed == (morale < b.routMorale));
        const double back = 10.0 * b.garrisonSurviveOnLoss * (routed ? 0.5 : 1.0);
        CHECK_NEAR(sim.manpower(), back, 1e-9);
    }
}

TEST(escort_soldiers_leave_and_return_to_the_pool) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.riskAversion = 0.0;
    LogisticsSim sim(g, b);
    sim.returnTroops(10.0);

    DispatchOrder o = order("sanctuary", "depot", someCargo());
    o.escortTroops = 4.0;
    auto r = sim.dispatch(o);
    CHECK(r);
    CHECK_NEAR(sim.manpower(), 6.0, 1e-12);
    CHECK_NEAR(sim.caravan(r.id)->escortTroops, 4.0, 1e-12);
    DispatchOrder greedy = order("sanctuary", "depot", someCargo());
    greedy.escortTroops = 50.0;  // only what the pool has
    auto r2 = sim.dispatch(greedy);
    CHECK_NEAR(sim.caravan(r2.id)->escortTroops, 6.0, 1e-12);
    CHECK_NEAR(sim.manpower(), 0.0, 1e-12);

    ByteWriter w;  // the soldiers on the road are saved with their caravan
    sim.save(w);
    LogisticsSim restored(g, b);
    ByteReader rd(w.data());
    CHECK(restored.load(rd));
    CHECK_NEAR(restored.caravan(r.id)->escortTroops, 4.0, 1e-12);

    CHECK(sim.cancel(r2.id));  // turned back: all return
    CHECK_NEAR(sim.manpower(), 6.0, 1e-12);
    sim.advance(200.0);  // delivered: all return
    CHECK(sim.stats().delivered == 1);
    CHECK_NEAR(sim.manpower(), 10.0, 1e-9);
}

TEST(quest_faction_zones_follow_standing_and_fade) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.remnantDecayPerDay = 0.1;  // gone in 10 days
    LogisticsSim sim(g, b);
    InfluenceZone bos = raiderZone();
    bos.faction = "brotherhood";
    sim.threat().zones().push_back(bos);
    sim.updateZoneActivity();
    const EdgeIndex ab = edgeBetween(g, "a", "bridge");
    CHECK_NEAR(sim.threat().edgeThreat(ab), 0.0, 1e-12);  // not in the Commonwealth yet

    sim.setFactionStanding("brotherhood", FactionStanding::Hostile);
    const double hostile = sim.threat().edgeThreat(ab);
    CHECK(hostile > 0.0);
    sim.setFactionStanding("brotherhood", FactionStanding::Friendly);
    CHECK_NEAR(sim.threat().edgeThreat(ab), 0.0, 1e-12);

    sim.setFactionStanding("brotherhood", FactionStanding::Destroyed);  // remnant
    CHECK_NEAR(sim.threat().edgeThreat(ab), hostile, 1e-9);
    sim.advance(24.0 * 5);
    const double half = sim.threat().edgeThreat(ab);
    CHECK(half > 0.0 && half < hostile);
    sim.advance(24.0 * 6);
    CHECK_NEAR(sim.threat().edgeThreat(ab), 0.0, 1e-12);
    CHECK_NEAR(sim.faction("brotherhood")->remnant, 0.0, 1e-12);
    sim.setFactionStanding("brotherhood", FactionStanding::Destroyed);  // no second remnant
    CHECK_NEAR(sim.faction("brotherhood")->remnant, 0.0, 1e-12);
}

TEST(friendly_factions_lower_ambush_rates) {
    RoadGraph g = makeGraph();
    g.addNode({"hw", "Highway end", NodeKind::Junction, {0, -20000}, 0.0, "", ""});
    const EdgeIndex highway = g.addEdge("sanctuary", "hw", RoadKind::Highway);
    const EdgeIndex street = edgeBetween(g, "a", "bridge");
    Balance b;
    LogisticsSim sim(g, b);
    CHECK_NEAR(sim.ambushRateFactor(g.edge(highway)), 1.0, 1e-12);
    sim.setFactionStanding("brotherhood", FactionStanding::Friendly);
    CHECK_NEAR(sim.ambushRateFactor(g.edge(highway)), 1.0 - b.bosPatrolCover, 1e-12);
    CHECK_NEAR(sim.ambushRateFactor(g.edge(street)), 1.0, 1e-12);  // patrols keep to highways
    sim.setFactionStanding("railroad", FactionStanding::Friendly);
    CHECK_NEAR(sim.ambushRateFactor(g.edge(street)), 1.0 - b.railroadIntel, 1e-12);
    sim.setFactionStanding("railroad", FactionStanding::Destroyed);  // intel gone
    CHECK_NEAR(sim.ambushRateFactor(g.edge(street)), 1.0, 1e-12);
}

TEST(hostile_institute_raids_anywhere_and_artillery_helps) {
    RoadGraph g = makeGraph();  // no zones at all: no threat anywhere
    Balance b = quietBalance();
    b.riskAversion = 0.0;
    b.synthRaidPerDay = 1000.0;
    for (bool hostile : {false, true}) {
        LogisticsSim sim(g, b, 9);
        if (hostile) sim.setFactionStanding("institute", FactionStanding::Hostile);
        CHECK(sim.dispatch(order("sanctuary", "depot", someCargo())));
        sim.advance(1.0);
        bool synths = false;
        for (const auto& e : sim.drainEvents())
            synths |= e.type == EventType::AmbushStarted && e.faction == "institute";
        CHECK(synths == hostile);
    }

    Balance art = b;
    art.artilleryNode = "sanctuary";
    art.artilleryRange = 25000;
    LogisticsSim sim(g, art);
    CHECK(!sim.artilleryCovers({0, 0}));  // not until Old Guns
    sim.setArtillery(true);
    CHECK(sim.artilleryCovers({20000, 0}));
    CHECK(!sim.artilleryCovers({60000, 0}));
}

TEST(faction_state_survives_save_load) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim a(g, b);
    a.setFactionStanding("brotherhood", FactionStanding::Destroyed);
    a.setFactionStanding("railroad", FactionStanding::Friendly);
    a.setArtillery(true);
    a.advance(24.0);
    ByteWriter w;
    a.save(w);
    LogisticsSim restored(g, b);
    ByteReader r(w.data());
    CHECK(restored.load(r));
    CHECK(r.atEnd());
    CHECK(restored.faction("brotherhood")->standing == FactionStanding::Destroyed);
    CHECK_NEAR(restored.faction("brotherhood")->remnant, a.faction("brotherhood")->remnant, 1e-12);
    CHECK(restored.faction("railroad")->standing == FactionStanding::Friendly);
    CHECK(restored.artilleryCovers(g.node(g.find("sanctuary")).pos) == a.artilleryCovers(g.node(g.find("sanctuary")).pos));
}

// ------------------------------------------------------------------ battles (round 5)

namespace {
Battle fight(double minutemen, double synths, double enemy, BattlePlan plan, double morale = 60.0) {
    Battle b;
    b.kind = BattleKind::Assault;
    b.minutemen = b.startMinutemen = minutemen;
    b.synths = b.startSynths = synths;
    b.enemy = b.startEnemy = enemy;
    b.morale = morale;
    b.plan = plan;
    return b;
}
}  // namespace

TEST(battles_are_fought_in_rounds_with_morale) {
    Balance bal;
    Battle strong = fight(30, 0, 5, BattlePlan::Frontal);
    int rounds = 0;
    while (fightRound(strong, bal) == BattleOutcome::Ongoing) ++rounds;
    CHECK(strong.outcome == BattleOutcome::Won);
    CHECK(strong.minutemen > 25.0);

    Battle shaky = fight(10, 0, 40, BattlePlan::Frontal, 40.0);  // outnumbered settlers
    while (fightRound(shaky, bal) == BattleOutcome::Ongoing) {}
    CHECK(shaky.outcome == BattleOutcome::Routed || shaky.outcome == BattleOutcome::Lost);

    Battle synths = fight(0, 10, 40, BattlePlan::Frontal);  // no fear: never routs
    while (fightRound(synths, bal) == BattleOutcome::Ongoing) {}
    CHECK(synths.outcome != BattleOutcome::Routed);

    Battle encircle = fight(60, 0, 10, BattlePlan::Encircle);  // the enemy cannot run
    while (fightRound(encircle, bal) == BattleOutcome::Ongoing) {}
    CHECK(encircle.outcome == BattleOutcome::Won && !encircle.enemyRouted);

    Battle retreat = fight(20, 0, 20, BattlePlan::Frontal, 80.0);
    retreat.retreatOrdered = true;
    CHECK(fightRound(retreat, bal) == BattleOutcome::Withdrew);
    CHECK_NEAR(retreat.minutemen, 20 * (1.0 - bal.battleRetreatLoss), 1e-9);
    Battle panic = fight(20, 0, 20, BattlePlan::Frontal, 10.0);
    panic.retreatOrdered = true;
    CHECK(fightRound(panic, bal) == BattleOutcome::Routed);
    CHECK_NEAR(panic.minutemen, 20 * (1.0 - bal.battleRoutLoss), 1e-9);
}

TEST(enemies_learn_plans_and_tricks_backfire) {
    bool backfire = false;
    CHECK_NEAR(planEffect(BattlePlan::Flank, 0.0, backfire), 1.0, 1e-12);
    CHECK(!backfire);
    CHECK_NEAR(planEffect(BattlePlan::Flank, 1.0, backfire), 0.7, 1e-12);  // a read flank: they guard that side
    CHECK_NEAR(planEffect(BattlePlan::Ambush, 0.8, backfire), 0.5, 1e-12);
    CHECK(backfire);

    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.raidCooldownHours = 0.0;  // test back-to-back familiarity learning without cooldown delay
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(gunnerZone("gz", {40000, 0}));
    InfluenceZone rz = raiderZone();
    rz.id = "rz";
    rz.center = {200000, 0};
    sim.threat().zones().push_back(rz);
    sim.returnTroops(100.0);
    for (int i = 0; i < 3; ++i) {
        CHECK(sim.orderRaid(0, 5, 0, BattlePlan::Ambush).has_value());
        CHECK(sim.orderRaid(1, 5, 0, BattlePlan::Ambush).has_value());
        sim.advance(6.0);  // finish each raid before ordering the next
    }
    // Gunners (learning 1.0) know the ambush by now; raiders (0.3) barely.
    CHECK(sim.planFamiliarity("gunners", BattlePlan::Ambush) > 0.5);
    CHECK(sim.planFamiliarity("raiders", BattlePlan::Ambush) < 0.3);
    sim.advance(24.0 * 60);  // memories fade
    CHECK(sim.planFamiliarity("gunners", BattlePlan::Ambush) < 0.2);
}

TEST(orders_reach_the_field_after_the_radio_delay) {
    RoadGraph g = makeGraph();
    for (double delay : {0.0, 1.5}) {
        Balance b = quietBalance();
        b.commandDelayHours = delay;
        LogisticsSim sim(g, b);
        sim.threat().zones().push_back(gunnerZone("gz", {40000, 0}));
        sim.returnTroops(30.0);
        auto id = sim.orderAssault(0, 20, 0, BattlePlan::Siege);  // a long, slow fight
        CHECK(id.has_value());
        CHECK(sim.orderRetreat(*id));
        sim.advance(1.0);  // round 1
        const Battle* bt = sim.battle(*id);
        if (delay == 0.0) {
            CHECK(!bt);  // retreated at the first round
        } else {
            CHECK(bt && bt->outcome == BattleOutcome::Ongoing);  // the order is still on its way
            sim.advance(1.0);
            CHECK(!sim.battle(*id));
        }
        CHECK(sim.manpower() > 25.0);  // fell back in order
    }
}

TEST(assault_takes_a_sector_and_raids_weaken_one) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    const EdgeIndex ab = edgeBetween(g, "a", "bridge");
    const double before = sim.threat().edgeThreat(ab);

    sim.returnTroops(60.0);
    auto raid = sim.orderRaid(0, 20, 0, BattlePlan::HitAndRun);
    CHECK(raid.has_value());
    const double weaponsBefore = sim.weapons();
    sim.advance(4.0);
    // Weak by the share of their supply train killed (x0.5 .. x1.5), loot carried home.
    CHECK(sim.threat().zones()[0].suppression >= b.raidSuppression * 0.5 - 1e-12);
    CHECK(sim.threat().zones()[0].suppression <= b.raidSuppression * 1.5 + 1e-12);
    CHECK(sim.threat().edgeThreat(ab) < before);
    CHECK(sim.lastSalvage().zone == 0 && sim.lastSalvage().recruits == 0.0);
    CHECK(sim.weapons() >= weaponsBefore - 20.0 * b.kitLoss);  // kits lost in the fight, loot came back
    sim.advance(b.raidDays * 1.5 * 24.0);
    CHECK_NEAR(sim.threat().zones()[0].suppression, 0.0, 1e-12);

    auto assault = sim.orderAssault(0, 40, 0, BattlePlan::Flank);
    CHECK(assault.has_value());
    CHECK(!sim.orderAssault(0, 5, 0, BattlePlan::Flank).has_value());  // already under way
    sim.advance(12.0);
    CHECK(sim.threat().zones()[0].playerHeld);
    CHECK(sim.threat().zones()[0].garrison > 30.0);  // the victors hold it
    bool taken = false;
    for (const auto& e : sim.drainEvents()) taken |= e.type == EventType::ZoneTaken;
    CHECK(taken);
}

TEST(automatic_garrison_keeps_assault_survivors_for_one_day) {
    RoadGraph g = makeGraph();
    const Balance b = quietBalance();
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.returnTroops(60.0);
    sim.setAutoGarrison(true);
    CHECK(sim.orderAssault(0, 40, 0, BattlePlan::Flank).has_value());
    sim.advance(12.0);
    double takenAt = -1.0;
    for (const auto& e : sim.drainEvents()) {
        if (e.type == EventType::ZoneTaken) takenAt = e.time;
        CHECK(e.type != EventType::GarrisonMoved || e.ours >= 0.0);
    }
    CHECK(takenAt >= 0.0);
    const double survivors = sim.threat().zones()[0].garrison;
    CHECK(survivors > 30.0);
    CHECK_NEAR(sim.assignGarrison(0, -3.0), -3.0, 1e-9);

    LogisticsSim reloaded(g, b);
    reloaded.threat().zones().push_back(raiderZone());
    ByteWriter w;
    sim.save(w);
    ByteReader r(w.data());
    CHECK(reloaded.load(r) && r.atEnd());
    CHECK(reloaded.autoGarrison());
    reloaded.advanceTo(takenAt + 23.75);
    CHECK_NEAR(reloaded.threat().zones()[0].garrison, survivors - 3.0, 1e-9);
    reloaded.advanceTo(takenAt + 24.0);
    CHECK_NEAR(reloaded.threat().zones()[0].garrison, 2.0, 1e-9);
    bool withdrawn = false;
    for (const auto& e : reloaded.drainEvents())
        if (e.type == EventType::GarrisonMoved && e.zone == 0 && e.ours < 0.0) withdrawn = true;
    CHECK(withdrawn);
}

TEST(spoiling_attack_and_defense_battles) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b, 2);
    sim.threat().zones().push_back(raiderZone());
    sim.returnTroops(80.0);
    sim.lairCleared("lair");
    CHECK(sim.lairRespawned("lair"));
    CHECK(sim.spoilingAttack(0, 30, 0).has_value());
    sim.advance(4.0);
    CHECK(!sim.threat().zones()[0].underAttack);  // the attack never came
    CHECK(sim.threat().zones()[0].playerHeld);

    // A garrison with a plan fights the next one in rounds and holds.
    sim.assignGarrison(0, 40.0);
    CHECK(sim.setDefensePlan(0, BattlePlan::Ambush));
    CHECK(sim.lairRespawned("lair"));
    sim.advance(b.zoneHoldHours + 12.0);
    CHECK(sim.threat().zones()[0].playerHeld);
    CHECK(sim.threat().zones()[0].garrison > 30.0);
}

TEST(checkpoints_warn_relay_supply_and_cost_soldiers) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.returnTroops(5.0);
    sim.lairCleared("lair");
    CHECK(sim.addCheckpoint("bridge", 1.0, 2.0).has_value());
    CHECK_NEAR(sim.manpower(), 3.0, 1e-12);
    CHECK_NEAR(sim.threat().checkpoints()[0].troops, 2.0, 1e-12);

    sim.drainEvents();
    CHECK(sim.lairRespawned("lair"));  // the checkpoint saw them coming
    const auto ev = sim.drainEvents();
    CHECK(!ev.empty() && ev[0].type == EventType::ZoneAttacked);
    CHECK_NEAR(ev[0].holdHours, b.zoneHoldHours + b.checkpointWarningHours, 1e-9);

    // Supply: near the checkpoint (relay) yes, far away no; a delivery makes a depot.
    CHECK_NEAR(sim.supplyAt(g.node(g.find("bridge")).pos), 1.0, 1e-12);
    CHECK_NEAR(sim.supplyAt({80000, 0}), b.outOfSupply, 1e-12);
    sim.setOwnedSettlements({"depot"});
    CHECK_NEAR(sim.supplyAt({80000, 0}), 1.0, 1e-12);
}

TEST(automatic_and_chosen_checkpoints) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.autoCheckpointMax = 2;
    b.checkpointRaidPerDay = 0.0;  // checkpoints in enemy land get raided: not tested here
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();

    // Sites: unheld chokepoints, the most dangerous first, bridges first on ties.
    auto sites = sim.checkpointSites();
    CHECK(sites.size() == 3 && sites[0] == "bridge");
    CHECK(sim.siteDanger("bridge") == 4);
    CHECK(sim.siteDanger("nowhere") == -1);
    CHECK(sim.checkpointSuppliers("bridge").empty());  // nobody owns a settlement
    sim.setOwnedSettlements({"sanctuary", "depot"});
    auto pay = sim.checkpointSuppliers("a");
    CHECK(pay.size() == 2 && pay[0] == "sanctuary");

    // The player's own checkpoint takes a site off the list; C.H.A.S.E. never counts it.
    sim.returnTroops(20.0);
    CHECK(sim.addCheckpoint("c", 1.0, 2.0).has_value());
    CHECK(sim.checkpointSites().size() == 2);
    CHECK(sim.autoCheckpointCount() == 0);

    // Off on a new install; on: the sites in order (the game builds on the first it can
    // pay for), then a day's wait.
    CHECK(!sim.autoCheckpoints());
    CHECK(sim.nextAutoCheckpoints().empty());
    sim.setAutoCheckpoints(true);
    const auto candidates = sim.nextAutoCheckpoints();
    CHECK(candidates.size() == 2 && candidates[0] == "bridge" && candidates[1] == "a");
    const std::string first = candidates[0];
    CHECK(sim.nextAutoCheckpoints().empty());  // cooldown
    CHECK(sim.addCheckpoint(first, 1.0, b.checkpointTroops, true).has_value());
    CHECK(sim.autoCheckpointCount() == 1);
    CHECK(chokepointReport(sim, g).find("[AUTO] Old Bridge") != std::string::npos);
    sim.advance(b.autoCheckpointCooldownHours + 0.5);
    const auto later = sim.nextAutoCheckpoints();
    const std::string second = later.empty() ? std::string() : later[0];
    CHECK(second == "a");  // still dangerous outside the bridge's cover
    CHECK(sim.addCheckpoint(second, 1.0, b.checkpointTroops, true).has_value());

    // The cap, then the reserve left in the pool.
    sim.advance(b.autoCheckpointCooldownHours + 0.5);
    CHECK(sim.nextAutoCheckpoints().empty());  // at autoCheckpointMax
    b.autoCheckpointMax = 5;
    sim.takeTroops(sim.manpower() - (b.autoCheckpointReserve + 1.0));
    CHECK(sim.nextAutoCheckpoints().empty());  // would leave fewer than the reserve

    // Saved and loaded.
    ByteWriter w;
    sim.save(w);
    LogisticsSim loaded(g, b);
    loaded.threat().zones().push_back(raiderZone());
    loaded.setOwnedSettlements({"sanctuary", "depot"});
    ByteReader r(w.data());
    CHECK(loaded.load(r));
    CHECK(loaded.autoCheckpoints());
    CHECK(loaded.autoCheckpointCount() == 2);

    // Quiet roads for a week: the automatic posts are mothballed (they stand, nobody
    // mans them, no cover, off the cap); the player's is untouched.
    sim.drainEvents();
    const double pool = sim.manpower();
    sim.setZoneModifier("bridge_raiders", 0.0);
    sim.advance(b.autoCheckpointQuietDays * 24.0 + 1.0);
    auto count = [&](EventType t) {
        int n = 0;
        for (const auto& e : sim.drainEvents()) n += e.type == t ? 1 : 0;
        return n;
    };
    CHECK(count(EventType::CheckpointMothballed) == 2);
    CHECK(sim.autoCheckpointCount() == 0);
    CHECK(sim.threat().checkpoints().size() == 3);
    CHECK_NEAR(sim.manpower(), pool + 2.0 * b.checkpointTroops, 1e-9);
    CHECK(chokepointReport(sim, g).find("[IDLE] Old Bridge") != std::string::npos);
    CHECK(sim.checkpointSites().empty());  // the posts still stand there
    ByteWriter w2;
    sim.save(w2);
    LogisticsSim idle(g, b);
    idle.threat().zones().push_back(raiderZone());
    ByteReader r2(w2.data());
    CHECK(idle.load(r2));
    CHECK(idle.autoCheckpointCount() == 0 && idle.threat().checkpoints().size() == 3);
    CHECK(chokepointReport(idle, g).find("[IDLE] Old Bridge") != std::string::npos);

    // The raiders come back: both are manned again at once, no new materials.
    sim.setZoneModifier("bridge_raiders", 1.0);
    EdgeIndex abEdge = kInvalidEdge;
    for (EdgeIndex e : g.edgesAt(g.find("a")))
        if (g.edge(e).other(g.find("a")) == g.find("bridge")) abEdge = e;
    CHECK(sim.threat().edgeThreat(abEdge) == sim.threat().edgeSample(abEdge).raw);  // no cover yet
    sim.advance(0.5);
    CHECK(count(EventType::CheckpointRemanned) == 2);
    CHECK(sim.autoCheckpointCount() == 2);
    CHECK_NEAR(sim.manpower(), pool, 1e-9);
    CHECK(sim.threat().edgeThreat(abEdge) < sim.threat().edgeSample(abEdge).raw);  // covered again
}

TEST(construction_convoys_build_checkpoints_by_tier) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.checkpointRaidPerDay = 0.0;
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary", "depot"});
    sim.returnTroops(10.0);

    // Tiers by danger : 0-2 small post, 3-4 fortified, 5 bunker.
    CHECK(b.checkpointTier(0) == 0 && b.checkpointTier(2) == 0);
    CHECK(b.checkpointTier(3) == 1 && b.checkpointTier(4) == 1 && b.checkpointTier(5) == 2);
    CHECK(sim.siteTier("bridge") == 1);  // danger 4
    CHECK(sim.siteTier("nowhere") == -1);

    // The convoy leaves with the tier's soldiers; the site is spoken for meanwhile.
    Cargo scrap;
    scrap.add({0x731A3, CargoCategory::Materials, 0.2f, 25});
    const auto res = sim.dispatchBuild(order("sanctuary", "", scrap), "bridge", false);
    CHECK(res);
    CHECK_NEAR(sim.manpower(), 7.0, 1e-9);
    for (const auto& id : sim.checkpointSites()) CHECK(id != "bridge");
    CHECK(!sim.dispatchBuild(order("sanctuary", "", scrap), "bridge", false));
    const auto autoRes = sim.dispatchBuild(order("depot", "", scrap), "c", true);
    CHECK(autoRes);
    CHECK(sim.autoCheckpointCount() == 1);  // counted while on its way

    ByteWriter w;
    sim.save(w);
    LogisticsSim loaded(g, b);
    loaded.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(loaded.load(r));
    CHECK(loaded.autoCheckpointCount() == 1);

    // On arrival the soldiers build: no cover until it is finished.
    EdgeIndex abEdge = kInvalidEdge;
    for (EdgeIndex e : g.edgesAt(g.find("a")))
        if (g.edge(e).other(g.find("a")) == g.find("bridge")) abEdge = e;
    sim.drainEvents();
    sim.advance(res.plannedHours + 0.3);
    bool building = false, delivered = false;
    for (const auto& e : sim.drainEvents()) {
        building |= e.type == EventType::CheckpointBuilding && e.node == g.find("bridge");
        delivered |= e.type == EventType::Delivered && e.caravan == res.id;
    }
    CHECK(building && !delivered);
    const Checkpoint* post = nullptr;
    for (const auto& cp : sim.threat().checkpoints())
        if (cp.node == g.find("bridge")) post = &cp;
    CHECK(post && post->building && !post->manned());
    CHECK_NEAR(post->troops, 3.0, 1e-9);
    CHECK_NEAR(post->strength, 1.5, 1e-9);
    CHECK(sim.threat().edgeThreat(abEdge) == sim.threat().edgeSample(abEdge).raw);
    CHECK(chokepointReport(sim, g).find("[BUILD] Old Bridge") != std::string::npos);

    sim.advance(b.checkpointBuildHours);
    bool built = false;
    for (const auto& e : sim.drainEvents()) built |= e.type == EventType::CheckpointBuilt && e.node == g.find("bridge");
    CHECK(built);
    CHECK(sim.threat().edgeThreat(abEdge) < sim.threat().edgeSample(abEdge).raw);

    // The 3D set: the nearest post within reach, its tier from its strength, and the
    // road's heading (degrees clockwise from north).
    CHECK(sim.checkpointNear({41000, 500}, 2000.0) == post);
    CHECK(sim.checkpointNear({41000, 500}, 500.0) == nullptr);
    CHECK(b.tierOfStrength(post->strength) == 1 && b.tierOfStrength(1.0) == 0 && b.tierOfStrength(2.0) == 2);
    const double heading = sim.siteHeading(g.find("bridge"));
    CHECK(heading >= 0.0 && heading < 360.0);
    CHECK_NEAR(sim.siteHeading(g.find("sanctuary")), 90.0, 1e-9);  // its only road runs east

    // Chokepoints on quiet roads are no sites at all.
    CHECK(!sim.checkpointSites().empty());
    sim.setZoneModifier("bridge_raiders", 0.0);
    CHECK(sim.checkpointSites().empty());

    // A settlement that is a chokepoint (an island behind it) is no site, never pays
    // for a post on itself, and a convoy to itself is refused before anything is paid.
    RoadGraph g2 = makeGraph();
    g2.addNode({"island", "Island", NodeKind::Settlement, {90000, 0}, 0.0, "", ""});
    g2.addEdge("depot", "island", RoadKind::Rubble);
    LogisticsSim sim2(g2, b);
    InfluenceZone z = raiderZone();
    z.center = {80000, 0};
    sim2.threat().zones().push_back(z);
    sim2.threat().rebuild();
    sim2.setOwnedSettlements({"sanctuary", "depot", "island"});
    for (const auto& id : sim2.checkpointSites()) CHECK(id != "depot");
    for (const auto& id : sim2.checkpointSuppliers("depot")) CHECK(id != "depot");
    CHECK(sim2.buildRefusal("depot", "depot") == DispatchError::SameNode);
    CHECK(sim2.buildRefusal("sanctuary", "c") == DispatchError::None);
}

TEST(field_commanders_get_wounded_never_killed) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(gunnerZone("gz", {40000, 0}));
    sim.setFieldCommander(FieldCommander::Preston);
    sim.returnTroops(3.0);
    auto id = sim.orderAssault(0, 3, 0, BattlePlan::Frontal);  // hopeless
    CHECK(id.has_value());
    CHECK(sim.battle(*id)->morale >= b.moraleMinutemen + b.prestonMorale - 1e-9);
    sim.advance(12.0);
    CHECK(sim.commanderWounded());
    bool wounded = false;
    for (const auto& e : sim.drainEvents()) wounded |= e.type == EventType::CommanderWounded;
    CHECK(wounded);
    CHECK(sim.fieldCommander() == FieldCommander::Preston);  // still in command later
    sim.advance(b.commanderWoundDays * 24.0);
    CHECK(!sim.commanderWounded());
    // down fighting beside the player in 3D: out for the same days, once
    CHECK(sim.woundCommander());
    CHECK(sim.commanderWounded());
    CHECK(!sim.woundCommander());
    sim.advance(b.commanderWoundDays * 24.0 + 0.5);
    CHECK(!sim.commanderWounded());
}

TEST(busy_roads_get_ambushed_more) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.riskAversion = 0.0;
    LogisticsSim sim(g, b);
    const EdgeIndex ab = edgeBetween(g, "a", "bridge");
    CHECK_NEAR(sim.ambushRateFactor(g.edge(ab)), 1.0, 1e-12);
    for (int i = 0; i < 4; ++i) {
        CHECK(sim.dispatch(order("sanctuary", "depot", someCargo())));
        sim.advance(20.0);
    }
    CHECK(sim.routeMemory(ab) > 0.2);
    CHECK(sim.ambushRateFactor(g.edge(ab)) > 1.2);
}

TEST(battles_survive_save_load) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    for (auto& d : b.doctrines)
        if (d.faction == "gunners") d.defense = {1.0, 0.0, 0.0, 0.0, 0.0, 0.0};  // they just stand: the battle lasts
    LogisticsSim a(g, b, 21);
    a.threat().zones().push_back(gunnerZone("gz", {40000, 0}));
    a.returnTroops(40.0);
    a.setFieldCommander(FieldCommander::Ronnie);
    auto id = a.orderAssault(0, 25, 0, BattlePlan::Siege);
    CHECK(id.has_value());
    a.advance(3.0);
    a.orderPlan(*id, BattlePlan::Flank);

    ByteWriter w;
    a.save(w);
    LogisticsSim restored(g, b, 99);
    restored.threat().zones().push_back(gunnerZone("gz", {40000, 0}));
    ByteReader r(w.data());
    CHECK(restored.load(r));
    CHECK(r.atEnd());
    CHECK(restored.fieldCommander() == FieldCommander::Ronnie);
    const Battle* x = a.battle(*id);
    const Battle* y = restored.battle(*id);
    CHECK(x && y);
    if (!x || !y) return;
    CHECK(y->round == x->round && y->plan == x->plan && y->pendingPlan == x->pendingPlan);
    CHECK(y->hours == x->hours && y->enemyPlan == x->enemyPlan);
    CHECK_NEAR(y->minutemen, x->minutemen, 1e-12);
    CHECK_NEAR(restored.planFamiliarity("gunners", BattlePlan::Siege), a.planFamiliarity("gunners", BattlePlan::Siege), 1e-12);
    a.advance(5.0);
    restored.advance(5.0);
    const Battle* x2 = a.battle(*id);
    const Battle* y2 = restored.battle(*id);
    CHECK((x2 == nullptr) == (y2 == nullptr));
    if (x2 && y2) CHECK_NEAR(x2->enemy, y2->enemy, 1e-9);
}

// ------------------------------------------------------------------ settlements
// A fallen settlement is occupied in our system only
// (settlers stay, the workshop keeps its owner); a lair taken by an ordered assault
// is swept (generic enemies found dead) when the player first walks in.

namespace {
Balance noAmbushBalance() {
    Balance b = quietBalance();
    b.ambushPerHour.fill(0.0);
    b.attritionPerHour.fill(0.0);
    return b;
}
}  // namespace

// Beasts hold no posts (2026-12-06: "ghouls or anything not intelligent cannot set up a post, it is
// against the lore"): none built even with a post in their doctrine, none taken over, and one from
// an older save is gone at the next step.
TEST(beasts_hold_no_posts) {
    RoadGraph g = makeGraph();
    Balance b = noAmbushBalance();
    b.enemyPostPerDay = 100.0;
    for (auto& d : b.doctrines)
        if (d.faction == "ghouls") {
            d.postsCalm = d.postsTight = 2.0;  // the data says yes: the rule says no
            CHECK(d.beasts());
        }
    CHECK(!b.doctrine("gunners").beasts() && !b.doctrine("raiders").beasts());
    LogisticsSim sim(g, b, 9);
    InfluenceZone nest = gunnerZone("nest", {60000, 0});
    nest.faction = "ghouls";
    sim.threat().zones().push_back(nest);
    sim.updateZoneActivity();
    sim.threat().rebuild();
    CHECK(sim.addEnemyPost("bridge", "ghouls", 0));  // as an older save or the console put one
    sim.advance(48.0);
    CHECK(sim.threat().enemyPosts().empty());
}

// An occupied settlement's ground is its occupiers' on the map, even where a settlement of ours
// reaches (2026-12-06: Red Rocket, taken by raiders, stayed blue next to Sanctuary).
TEST(occupied_settlement_ground_is_the_occupiers) {
    RoadGraph g = makeGraph();
    Balance b = noAmbushBalance();
    b.influenceSettlement = 400.0;  // ours would reach across the whole map
    for (auto& d : b.doctrines)
        if (d.faction == "gunners") d.defense = {1.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    LogisticsSim sim(g, b, 4);
    sim.threat().zones().push_back(gunnerZone("gz", {60000, 0}));
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary", "depot"});
    const NodeIndex depot = g.find("depot");
    const NodeIndex home = g.find("sanctuary");
    CHECK(sim.attackSettlement("depot"));
    sim.advance(7.0);
    CHECK(sim.isOccupied(depot));
    const auto& inf = sim.influence();
    const int at = sim.provinceAt(g.node(depot).pos);
    const int ours = sim.provinceAt(g.node(home).pos);
    CHECK(at >= 0 && inf[static_cast<std::size_t>(at)] > 0);  // theirs, not ours (0)
    CHECK(ours >= 0 && inf[static_cast<std::size_t>(ours)] == 0);
}

TEST(fallen_settlement_is_occupied_and_cut_off) {
    RoadGraph g = makeGraph();
    Balance b = noAmbushBalance();
    b.manpowerPerSettlementDay = 1.0;
    for (auto& d : b.doctrines)
        if (d.faction == "gunners") d.defense = {1.0, 0.0, 0.0, 0.0, 0.0, 0.0};  // they just stand (doctrine: its own test)
    LogisticsSim sim(g, b, 4);
    sim.threat().zones().push_back(gunnerZone("gz", {60000, 0}));  // next to the depot
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary", "depot"});
    const NodeIndex depot = g.find("depot");

    CHECK(sim.attackSettlement("depot"));
    CHECK(!sim.attackSettlement("depot"));  // already coming
    auto ev = sim.drainEvents();
    CHECK(ev.size() == 1 && ev[0].type == EventType::SettlementAttacked);
    CHECK(ev[0].node == depot && ev[0].faction == "gunners" && ev[0].zone == 0);
    CHECK_NEAR(ev[0].holdHours, b.zoneHoldHours, 1e-9);

    // Nobody defends it. A convoy on its way there turns back when it falls.
    sim.advance(3.0);
    CHECK(sim.dispatch(order("sanctuary", "depot", someCargo())));
    sim.advance(4.0);
    CHECK(sim.isOccupied(depot));
    CHECK(sim.settlement("depot")->occupiers >= 1.0);
    CHECK(sim.caravans().empty());
    bool occupied = false, turned = false;
    for (const auto& e : sim.drainEvents()) {
        occupied |= e.type == EventType::SettlementOccupied && e.node == depot && !e.flag;
        turned |= e.type == EventType::Cancelled && e.node == g.find("sanctuary");
    }
    CHECK(occupied && turned);

    // No convoys to or from it, no recruits, no supply; no garrison can go there.
    CHECK(sim.dispatch(order("sanctuary", "depot", someCargo())).error == DispatchError::Occupied);
    CHECK(sim.dispatch(order("depot", "sanctuary", someCargo())).error == DispatchError::Occupied);
    sim.setRecruitment(2, 0.0);
    const double before = sim.manpower();
    sim.advance(24.0);
    CHECK_NEAR(sim.manpower() - before, 1.0, 1e-6);  // Sanctuary only
    CHECK_NEAR(sim.supplyAt(g.node(depot).pos), b.outOfSupply, 1e-12);
    CHECK_NEAR(sim.assignSettlementGarrison("depot", 1.0), 0.0, 1e-12);
    CHECK(sim.occupiedCount() == 1);

    // An ordered assault frees it; the victors stay as its garrison.
    sim.returnTroops(40.0);
    CHECK(!sim.orderLiberation("sanctuary", 10, 0, BattlePlan::Frontal).has_value());  // not occupied
    CHECK(sim.orderLiberation("depot", 30, 0, BattlePlan::Flank).has_value());
    sim.advance(12.0);
    CHECK(!sim.isOccupied(depot));
    CHECK(sim.settlement("depot")->garrison > 15.0);  // fighters count by their strength (unitPower) since 2026-11-15
    bool liberated = false;
    for (const auto& e : sim.drainEvents()) liberated |= e.type == EventType::SettlementLiberated && e.node == depot;
    CHECK(liberated);
    CHECK(sim.dispatch(order("sanctuary", "depot", someCargo())));
}

TEST(settlement_defense_withdraw_and_3d_liberation) {
    RoadGraph g = makeGraph();
    Balance b = noAmbushBalance();
    LogisticsSim sim(g, b, 6);
    sim.threat().zones().push_back(gunnerZone("gz", {60000, 0}));
    sim.threat().rebuild();
    const NodeIndex depot = g.find("depot");

    // Walls, settlers and a garrison hold.
    CHECK(sim.setSettlementDefense("depot", 80.0, 10.0));
    sim.returnTroops(10.0);
    CHECK_NEAR(sim.assignSettlementGarrison("depot", 10.0), 10.0, 1e-12);
    CHECK(sim.attackSettlement("depot"));
    CHECK(sim.drainEvents()[0].winChance > 0.6);
    sim.advance(b.zoneHoldHours + 14.0);
    CHECK(!sim.isOccupied(depot));
    const double garrison = sim.settlement("depot")->garrison;
    CHECK(garrison > 0.0 && garrison <= 10.0);
    bool held = false;
    for (const auto& e : sim.drainEvents()) held |= e.type == EventType::SettlementHeld;
    CHECK(held);

    // Withdraw: occupied at once, the garrison marches home.
    CHECK(sim.attackSettlement("depot"));
    const double pool = sim.manpower();
    CHECK(sim.withdrawSettlement("depot"));
    CHECK(sim.isOccupied(depot));
    CHECK_NEAR(sim.manpower(), pool + garrison, 1e-9);
    CHECK(!sim.withdrawSettlement("depot"));
    bool withdrawn = false;
    for (const auto& e : sim.drainEvents()) withdrawn |= e.type == EventType::SettlementOccupied && e.flag;
    CHECK(withdrawn);

    // Survives a save.
    ByteWriter w;
    sim.save(w);
    LogisticsSim restored(g, b, 1);
    restored.threat().zones().push_back(gunnerZone("gz", {60000, 0}));
    ByteReader r(w.data());
    CHECK(restored.load(r));
    CHECK(r.atEnd());
    CHECK(restored.isOccupied(depot));
    CHECK_NEAR(restored.settlement("depot")->occupiers, sim.settlement("depot")->occupiers, 1e-12);
    CHECK_NEAR(restored.settlement("depot")->defenseRating, 80.0, 1e-12);
    CHECK(restored.settlement("depot")->attacker == "gunners");

    // With our army's liberation battle under way there, his kills go into it.
    {
        LogisticsSim lib(g, b, 2);
        lib.threat().zones().push_back(gunnerZone("gz", {60000, 0}));
        ByteReader rl(w.data());
        CHECK(lib.load(rl));
        lib.returnTroops(20.0);
        const auto id = lib.sendOrder(LogisticsSim::OrderKind::Liberation, "depot", 10.0, 0.0, BattlePlan::Frontal);
        CHECK(id && *id > 0);
        CHECK(lib.damageOccupiers("depot", 1.0));
        lib.advance(0.1);
        CHECK(!lib.isOccupied(depot));
    }

    // The player fights them in 3D: half killed, then the rest.
    const double occupiers = restored.settlement("depot")->occupiers;
    CHECK(restored.damageOccupiers("depot", 0.5));
    CHECK(restored.isOccupied(depot));
    CHECK_NEAR(restored.settlement("depot")->occupiers, occupiers * 0.5, 1e-9);
    CHECK(restored.damageOccupiers("depot", 1.0));
    CHECK(!restored.isOccupied(depot));
    CHECK(!restored.damageOccupiers("depot", 1.0));
}

// Answering Defend and getting there in time: the 3D fight decides, not the sim.
TEST(player_defends_a_settlement_in_person) {
    RoadGraph g = makeGraph();
    Balance b = noAmbushBalance();
    LogisticsSim sim(g, b, 8);
    sim.threat().zones().push_back(gunnerZone("gz", {60000, 0}));
    sim.threat().rebuild();
    const NodeIndex depot = g.find("depot");

    CHECK(!sim.playerDefendsSettlement("depot", true));  // no attack yet
    CHECK(sim.attackSettlement("depot"));
    const double attackers = sim.settlementAttackers("depot");
    CHECK(attackers > 1.0);
    CHECK(sim.playerDefendsSettlement("depot", true));
    sim.advance(b.zoneHoldHours * 3);  // past the deadline: no battle while he is there
    CHECK(sim.settlement("depot")->underAttack);
    CHECK(sim.battles().empty());

    // Saved mid-fight.
    ByteWriter w;
    sim.save(w);
    LogisticsSim restored(g, b, 1);
    restored.threat().zones().push_back(gunnerZone("gz", {60000, 0}));
    ByteReader r(w.data());
    CHECK(restored.load(r));
    CHECK(restored.settlement("depot")->playerDefending);

    // He killed half of them and left: the sim fights the rest at once.
    CHECK(sim.damageAttackers("depot", 0.5));
    CHECK_NEAR(sim.settlementAttackers("depot"), attackers * 0.5, 1e-9);
    CHECK(sim.playerDefendsSettlement("depot", false));
    sim.advance(0.5);
    CHECK(!sim.battles().empty() || !sim.settlement("depot")->underAttack);

    // Won in 3D.
    sim.drainEvents();
    CHECK(restored.resolveSettlementBattle("depot", true));
    CHECK(!restored.settlement("depot")->underAttack);
    bool held = false;
    for (const auto& e : restored.drainEvents()) held |= e.type == EventType::SettlementHeld;
    CHECK(held);
    CHECK(!restored.resolveSettlementBattle("depot", true));

    // Lost in 3D: occupied.
    CHECK(restored.attackSettlement("depot"));
    CHECK(restored.playerDefendsSettlement("depot", true));
    CHECK(restored.resolveSettlementBattle("depot", false));
    CHECK(restored.isOccupied(depot));
    CHECK(!restored.settlement("depot")->playerDefending);
}

// Package A: occupied settlers rise off-screen (Happiness, days occupied).
TEST(occupied_settlers_rise_up) {
    RoadGraph g = makeGraph();
    Balance b = noAmbushBalance();
    b.uprisingPerDay = 24.0;  // about one an hour at Happiness 50
    b.uprisingRampDays = 1.0;
    LogisticsSim sim(g, b, 11);
    sim.threat().zones().push_back(gunnerZone("gz", {60000, 0}));
    sim.threat().rebuild();
    const NodeIndex depot = g.find("depot");
    CHECK(!sim.settlementUprising("depot"));  // not occupied
    CHECK(sim.setSettlementDefense("depot", 0.0, 20.0));
    CHECK(sim.setSettlementHappiness("depot", 100.0));
    CHECK(sim.attackSettlement("depot"));
    CHECK(sim.withdrawSettlement("depot"));
    CHECK(sim.isOccupied(depot));
    sim.drainEvents();

    // Not while the player fights there in 3D.
    CHECK(sim.playerDefendsSettlement("depot", true));
    sim.advance(48.0);
    CHECK(sim.isOccupied(depot));
    for (const auto& e : sim.drainEvents()) CHECK(e.type != EventType::SettlementUprising);

    // Saved with its Happiness and the day it fell.
    ByteWriter w;
    sim.save(w);
    LogisticsSim restored(g, b, 3);
    restored.threat().zones().push_back(gunnerZone("gz", {60000, 0}));
    ByteReader r(w.data());
    CHECK(restored.load(r));
    CHECK(r.atEnd());
    CHECK_NEAR(restored.settlement("depot")->happiness, 100.0, 1e-12);
    CHECK_NEAR(restored.settlement("depot")->occupiedSince, sim.settlement("depot")->occupiedSince, 1e-12);
    CHECK(restored.settlement("depot")->playerDefending);

    // He leaves: 20 happy settlers rise and fight it out in rounds, sooner or later winning.
    CHECK(restored.playerDefendsSettlement("depot", false));
    bool rose = false, freed = false, crushed = false, fought = false;
    for (int h = 0; h < 96 && restored.isOccupied(depot); ++h) {
        restored.advance(1.0);
        fought |= restored.uprisingUnderWay("depot") && restored.isOccupied(depot);
        for (const auto& e : restored.drainEvents()) {
            rose |= e.type == EventType::SettlementUprising;
            freed |= e.type == EventType::SettlementLiberated;
            crushed |= e.type == EventType::UprisingCrushed;
        }
    }
    CHECK(rose && fought && freed);  // 15 rebels against 16: a first one may be crushed (and thin them)
    (void)crushed;
    CHECK(!restored.isOccupied(depot));
    CHECK(restored.settlement("depot")->garrison == 0.0);  // settlers, not soldiers

    // The player joins one in 3D: it waits for him, his kills decide.
    CHECK(sim.settlementUprising("depot"));
    CHECK(!sim.settlementUprising("depot"));  // one at a time
    sim.advance(24.0);
    CHECK(sim.uprisingUnderWay("depot"));
    CHECK(sim.isOccupied(depot));
    ByteWriter w2;
    sim.save(w2);
    LogisticsSim mid(g, b, 4);
    mid.threat().zones().push_back(gunnerZone("gz", {60000, 0}));
    ByteReader r2(w2.data());
    CHECK(mid.load(r2));
    CHECK(mid.uprisingUnderWay("depot"));
    const double holding = sim.settlement("depot")->occupiers;
    CHECK(sim.damageOccupiers("depot", 0.5));
    CHECK(sim.uprisingUnderWay("depot"));
    CHECK_NEAR(sim.settlement("depot")->occupiers, holding * 0.5, 1e-9);
    CHECK(sim.damageOccupiers("depot", 1.0));
    CHECK(!sim.uprisingUnderWay("depot"));
    CHECK(!sim.isOccupied(depot));

    // Unhappy and few: crushed (the game layer punishes the settlers).
    CHECK(sim.attackSettlement("depot"));
    CHECK(sim.withdrawSettlement("depot"));
    CHECK(sim.setSettlementDefense("depot", 0.0, 1.0));
    CHECK(sim.setSettlementHappiness("depot", 0.0));
    sim.drainEvents();
    CHECK(sim.settlementUprising("depot"));  // 0.25 rebels: over at once
    sim.advance(1.0);
    CHECK(sim.isOccupied(depot));
    CHECK(!sim.uprisingUnderWay("depot"));
    CHECK(sim.settlement("depot")->occupiers >= 1.0);
    bool lost = false;
    for (const auto& e : sim.drainEvents()) lost |= e.type == EventType::UprisingCrushed;
    CHECK(lost);

    // Happiness 0 or nobody left: never off-screen.
    sim.advance(24.0 * 10);
    CHECK(sim.isOccupied(depot));
    CHECK(sim.setSettlementDefense("depot", 0.0, 0.0));
    CHECK(sim.setSettlementHappiness("depot", 80.0));
    sim.advance(24.0 * 10);
    CHECK(sim.isOccupied(depot));
}

TEST(only_owned_frontline_settlements_are_attacked) {
    RoadGraph g = makeGraph();
    Balance b = noAmbushBalance();
    for (auto& d : b.doctrines) d.attackPerDay = 0.25;
    b.settlementAttackRate = 1.0;
    LogisticsSim sim(g, b, 9);
    sim.threat().zones().push_back(gunnerZone("gz", {60000, 0}));  // depot frontline, sanctuary rear
    sim.threat().rebuild();
    sim.setSettlementDefense("depot", 500.0, 20.0);  // holds every time
    sim.setSettlementDefense("sanctuary", 500.0, 20.0);

    int depot = 0, sanctuary = 0;
    auto run = [&](int days) {
        for (int h = 0; h < days * 24; ++h) {
            sim.advance(1.0);
            for (const auto& e : sim.drainEvents()) {
                if (e.type != EventType::SettlementAttacked) continue;
                (e.node == g.find("depot") ? depot : sanctuary) += 1;
            }
        }
    };
    run(40);
    CHECK(depot == 0 && sanctuary == 0);  // not ours: the game's own business
    sim.setOwnedSettlements({"sanctuary", "depot"});
    run(80);
    CHECK(depot > 0);
    CHECK(sanctuary == 0);
    CHECK(!sim.isOccupied(g.find("depot")));
}

TEST(assault_taken_lair_waits_for_the_player_sweep) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.returnTroops(60.0);
    CHECK(sim.orderAssault(0, 40, 0, BattlePlan::Flank).has_value());
    sim.advance(12.0);
    CHECK(sim.threat().zones()[0].playerHeld);
    CHECK(sim.lairNeedsSweep("lair"));
    CHECK(!sim.lairRespawned("lair"));  // the game never cleared it: no counterattack

    ByteWriter w;
    sim.save(w);
    LogisticsSim restored(g, b);
    restored.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(restored.load(r));
    CHECK(restored.lairNeedsSweep("lair"));

    CHECK(restored.lairSwept("lair"));
    CHECK(!restored.lairNeedsSweep("lair"));
    CHECK(!restored.lairSwept("lair"));
    CHECK(restored.lairRespawned("lair"));  // from now on a respawn is a counterattack
    CHECK(restored.requestSweep("lair"));  // console test: armed again while held
    CHECK(restored.lairNeedsSweep("lair"));

    // Cleared by the player in person: nothing to sweep.
    LogisticsSim cleared(g, b);
    cleared.threat().zones().push_back(raiderZone());
    CHECK(cleared.lairCleared("lair"));
    CHECK(!cleared.lairNeedsSweep("lair"));
}

// Holotape orders: targets nearest first, a forecast that changes nothing, battle places.
TEST(holotape_order_targets_and_forecast) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().zones().push_back(gunnerZone("gz", {60000, 0}));
    sim.threat().rebuild();
    using K = LogisticsSim::OrderKind;

    sim.learnSector(0, KnowledgeLevel::Found, "Scouted");
    sim.learnSector(1, KnowledgeLevel::Found, "Scouted");
    auto near = sim.orderTargets(K::Assault, {60000, 0});
    CHECK(near.size() == 2);
    CHECK(near[0] == "gz");
    CHECK(sim.orderTargets(K::Liberation, {0, 0}).empty());  // nothing occupied

    CHECK_NEAR(sim.forecastOrder(K::Assault, "gz", 10, 0, BattlePlan::Flank), -1.0, 1e-12);  // nobody to send
    sim.returnTroops(500.0);
    const double pool = sim.manpower();
    const double strong = sim.forecastOrder(K::Assault, near[1], pool, 0, BattlePlan::Flank);
    const double weak = sim.forecastOrder(K::Assault, near[1], 1, 0, BattlePlan::Frontal);
    CHECK(strong > 0.9);
    CHECK(weak < 0.2);
    CHECK(sim.forecastOrder(K::Raid, near[1], 20, 0, BattlePlan::HitAndRun) >= 0.0);
    CHECK_NEAR(sim.forecastOrder(K::Assault, "nowhere", 10, 0, BattlePlan::Flank), -1.0, 1e-12);
    CHECK_NEAR(sim.manpower(), pool, 1e-12);  // nothing sent
    CHECK(sim.battles().empty());
    CHECK_NEAR(sim.planFamiliarity("raiders", BattlePlan::Flank), 0.0, 1e-12);  // nothing learnt
    // No guns in range: a Barrage is fought (and forecast) as a Frontal assault.
    CHECK(sim.effectiveOrderPlan(K::Assault, near[1], BattlePlan::Barrage) == BattlePlan::Frontal);
    CHECK(sim.effectiveOrderPlan(K::Assault, near[1], BattlePlan::Flank) == BattlePlan::Flank);
    CHECK_NEAR(sim.forecastOrder(K::Assault, near[1], 5, 0, BattlePlan::Barrage),
               sim.forecastOrder(K::Assault, near[1], 5, 0, BattlePlan::Frontal), 1e-12);

    // The same order for real, and where it is fought.
    const int zone = near[1] == "gz" ? 1 : 0;
    auto id = sim.orderAssault(zone, 40, 0, BattlePlan::Flank);
    CHECK(id.has_value());
    CHECK(sim.battleIds().size() == 1 && sim.battleIds()[0] == *id);
    CHECK(sim.battlePlace(*id) == "lair");  // the raider sector's lair node
    CHECK(sim.battlePlace(9999).empty());

    // An occupied settlement is a liberation target.
    sim.setSettlementDefense("depot", 0.0, 0.0);
    CHECK(sim.attackSettlement("depot"));
    CHECK(sim.withdrawSettlement("depot"));
    auto free = sim.orderTargets(K::Liberation, {0, 0});
    CHECK(free.size() == 1 && free[0] == "depot");
    CHECK(sim.forecastOrder(K::Liberation, "depot", 30, 0, BattlePlan::Flank) >= 0.0);
}

// The guns need shells, reload, and a spotter; plans
// must suit the order; the player is told all of it (gunsLine).
TEST(artillery_needs_shells_reload_and_a_spotter) {
    RoadGraph g = makeGraph();
    Balance b = noAmbushBalance();
    b.artilleryNode = "sanctuary";
    b.artilleryRange = 50000;
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());                        // {40000, 0}: in range
    sim.threat().zones().push_back(gunnerZone("far", {200000, 0}));      // out of range
    sim.threat().rebuild();
    sim.returnTroops(100.0);
    using K = LogisticsSim::OrderKind;
    using S = LogisticsSim::GunStatus;
    const Vec2 near{40000, 0};

    CHECK(sim.gunStatus(near) == S::None);  // no Old Guns yet
    CHECK(gunsLine(sim).empty());
    sim.setArtillery(true);
    CHECK(sim.gunStatus(near) == S::NoShells);
    CHECK(gunsLine(sim).find("no shells") != std::string::npos);
    CHECK(sim.effectiveOrderPlan(K::Assault, "bridge_raiders", BattlePlan::Barrage) == BattlePlan::Frontal);
    sim.setArtilleryShells(2);
    CHECK(sim.gunStatus(near) == S::Ready);
    CHECK(sim.gunStatus({200000, 0}) == S::OutOfRange);
    CHECK(!sim.spotted(near));
    CHECK(gunsLine(sim, &near).find("No spotter") != std::string::npos);
    CHECK(sim.effectiveOrderPlan(K::Assault, "bridge_raiders", BattlePlan::Barrage) == BattlePlan::Barrage);
    // The battery that fires (2026-11-22: the 3D shells come from it, round the smoke)
    CHECK(sim.firingBattery(near) == "sanctuary");
    CHECK(sim.firingBattery({200000, 0}).empty());
    CHECK(b.artilleryPower <= 20.0);  // 2026-11-22: a barrage no longer wins alone

    // It fires: one shell used, the guns reload, the game is told.
    sim.drainEvents();
    CHECK(sim.orderAssault(0, 30, 0, BattlePlan::Barrage).has_value());
    bool fired = false;
    for (const auto& e : sim.drainEvents())
        if (e.type == EventType::ArtilleryFired) {
            fired = true;
            CHECK_NEAR(e.ours, 1.0, 1e-12);
        }
    CHECK(fired);
    CHECK(sim.artilleryShells() == 1);
    CHECK(sim.gunStatus(near) == S::Reloading);
    CHECK(gunsLine(sim).find("reloading") != std::string::npos);
    CHECK(sim.effectiveOrderPlan(K::Assault, "bridge_raiders", BattlePlan::Barrage) == BattlePlan::Frontal);

    // Kept through a save; ready again after the reload.
    ByteWriter w;
    sim.save(w);
    LogisticsSim restored(g, b);
    restored.threat().zones().push_back(raiderZone());
    restored.threat().zones().push_back(gunnerZone("far", {200000, 0}));
    ByteReader r(w.data());
    CHECK(restored.load(r));
    CHECK_NEAR(restored.gunReloadHours(), sim.gunReloadHours(), 1e-9);
    sim.advance(b.artilleryReloadHours + 1.0);
    CHECK(sim.gunStatus(near) == S::Ready);

    // A spotter: a checkpoint near the target.
    CHECK(sim.addCheckpoint("bridge", 1.0).has_value());
    CHECK(sim.spotted(near));

    // Plans must suit the order; an encirclement needs the numbers.
    const auto raidPlans = sim.orderPlans(K::Raid);
    CHECK(std::find(raidPlans.begin(), raidPlans.end(), BattlePlan::Flank) == raidPlans.end());
    CHECK(!sim.orderProblem(K::Raid, "bridge_raiders", 10, 0, BattlePlan::Flank).empty());
    CHECK(sim.orderProblem(K::Raid, "bridge_raiders", 10, 0, BattlePlan::HitAndRun).empty());
    CHECK(sim.orderProblem(K::Assault, "far", 1, 0, BattlePlan::Encircle).find("Encircle needs") != std::string::npos);
    CHECK(std::string(planBlurb(BattlePlan::Siege)).size() <= 60);
}

// Saves from before the war layer still load; a lair cleared in v2 is now held.
TEST(old_saves_still_load) {
    RoadGraph g = makeGraph();
    Balance b;
    for (std::uint32_t version : {1u, 2u}) {
        ByteWriter w = oldSave(version, 0.5, 300.0);
        LogisticsSim sim(g, b);
        sim.threat().zones().push_back(raiderZone());
        ByteReader r(w.data());
        CHECK(sim.load(r));
        CHECK(r.atEnd());
        CHECK_NEAR(sim.now(), 100.0, 1e-12);
        CHECK_NEAR(sim.threat().zones()[0].modifier, 0.5, 1e-12);
        CHECK(sim.threat().zones()[0].playerHeld == (version == 2));
        CHECK_NEAR(sim.manpower(), 0.0, 1e-12);
    }
}

// ------------------------------------------------------------------ sim

TEST(dispatch_validation) {
    RoadGraph g = makeGraph();
    Balance b;
    LogisticsSim sim(g, b);
    CHECK(sim.dispatch(order("sanctuary", "mars", someCargo())).error == DispatchError::UnknownNode);
    CHECK(sim.dispatch(order("depot", "depot", someCargo())).error == DispatchError::SameNode);
    CHECK(sim.dispatch(order("sanctuary", "depot", Cargo{})).error == DispatchError::EmptyCargo);
    // 30 rifles = 300 weight > one brahmin (250)
    CHECK(sim.dispatch(order("sanctuary", "depot", someCargo(0, 30))).error == DispatchError::OverCapacity);
    auto two = order("sanctuary", "depot", someCargo(0, 30));
    two.carrierCount = 2;
    CHECK(sim.dispatch(two));
}

TEST(safe_road_delivers_everything_on_time) {
    RoadGraph g = makeGraph();
    Balance b;
    LogisticsSim sim(g, b);
    auto r = sim.dispatch(order("sanctuary", "depot", someCargo()));
    CHECK(r);
    CHECK_NEAR(r.plannedHours, 80000.0 / 13500.0, 1e-9);

    sim.advance(r.plannedHours - 0.1);
    CHECK(sim.caravans().size() == 1);
    sim.advance(0.2);
    CHECK(sim.caravans().empty());

    auto events = sim.drainEvents();
    bool delivered = false;
    for (const auto& e : events) {
        if (e.type == EventType::Delivered) {
            delivered = true;
            CHECK(e.cargo.countOf(CargoCategory::Ammo) == 500);
            CHECK(e.cargo.countOf(CargoCategory::Weapons) == 4);
            CHECK(g.node(e.node).id == "depot");
            CHECK_NEAR(e.time, r.plannedHours, 1e-6);
        }
        CHECK(e.type != EventType::AmbushStarted);
    }
    CHECK(delivered);
    CHECK(sim.stats().delivered == 1);
}

TEST(dangerous_road_causes_ambushes_and_raids_feed_the_lair) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;  // force the bridge road
    int ambushes = 0, raids = 0, delivered = 0;
    std::uint32_t lootedRifles = 0;

    for (std::uint64_t seed = 1; seed <= 200; ++seed) {
        LogisticsSim sim(g, b, seed);
        sim.threat().zones().push_back(raiderZone());
        sim.threat().rebuild();
        auto o = order("sanctuary", "depot", someCargo());
        o.escortPower = 0.0;  // undefended
        CHECK(sim.dispatch(o));
        sim.advance(48.0);
        CHECK(sim.caravans().empty());
        for (const auto& e : sim.drainEvents()) {
            if (e.type == EventType::AmbushStarted) {
                ++ambushes;
                CHECK(e.faction == "raiders");
                CHECK(e.holdHours >= b.minHoldHours && e.holdHours <= b.maxHoldHours);
            }
            if (e.type == EventType::Raided) {
                ++raids;
                CHECK(g.node(e.node).id == "lair");
            }
            if (e.type == EventType::Delivered) ++delivered;
        }
        if (!sim.loot().empty()) {
            Cargo taken = sim.takeLoot(g.find("lair"));
            lootedRifles += taken.countOf(CargoCategory::Weapons);
            CHECK(sim.loot().empty());
        }
    }
    std::printf("    (200 undefended runs: %d ambushes, %d raids, %d delivered, %u rifles looted)\n",
                ambushes, raids, delivered, lootedRifles);
    CHECK(ambushes > 50);
    CHECK(raids > 20);
    CHECK(lootedRifles > 0);
    CHECK(ambushes + 0 >= raids);
}

TEST(escorts_win_more_often) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;
    auto raidRate = [&](double escort) {
        int raids = 0, ambushes = 0;
        for (std::uint64_t seed = 1; seed <= 300; ++seed) {
            LogisticsSim sim(g, b, seed);
            sim.threat().zones().push_back(raiderZone());
            sim.threat().rebuild();
            auto o = order("sanctuary", "depot", someCargo());
            o.escortPower = escort;
            sim.dispatch(o);
            sim.advance(48.0);
            for (const auto& e : sim.drainEvents()) {
                raids += e.type == EventType::Raided;
                ambushes += e.type == EventType::AmbushStarted;
            }
        }
        return ambushes ? static_cast<double>(raids) / ambushes : 0.0;
    };
    const double weak = raidRate(0.0);
    const double strong = raidRate(120.0);
    std::printf("    (raid rate per ambush: undefended %.2f, heavy escort %.2f)\n", weak, strong);
    CHECK(strong < weak);
}

TEST(player_can_take_over_a_fight) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;
    b.ambushPerHour = {1000, 1000, 1000, 1000, 1000, 1000};  // guaranteed ambush
    LogisticsSim sim(g, b, 7);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    auto r = sim.dispatch(order("sanctuary", "depot", someCargo(100, 10)));
    sim.advance(2.0);
    const Caravan* c = sim.caravan(r.id);
    CHECK(c && c->state == CaravanState::UnderAttack);

    CHECK(sim.playerEngaged(r.id));
    sim.advance(10.0);  // the 3D layer owns it; time passing must not resolve it
    c = sim.caravan(r.id);
    CHECK(c && c->state == CaravanState::Relieved);

    CHECK(sim.resolveByPlayer(r.id, true, 0.5));
    c = sim.caravan(r.id);
    CHECK(c && c->state == CaravanState::EnRoute);
    CHECK(c->cargo.countOf(CargoCategory::Weapons) <= 10);

    // Won, but the Brahmin fell: the convoy ends there and its cargo lies on the road
    // (not a raid, nothing goes to a lair).
    LogisticsSim two(g, b, 8);
    two.threat().zones().push_back(raiderZone());
    two.threat().rebuild();
    auto r2 = two.dispatch(order("sanctuary", "depot", someCargo(100, 10)));
    two.advance(2.0);
    CHECK(two.playerEngaged(r2.id));
    const auto raidedBefore = two.stats().raided;
    two.drainEvents();
    CHECK(two.resolveByPlayer(r2.id, true, 1.0, true));
    CHECK(two.caravan(r2.id) == nullptr);
    CHECK(two.stats().raided == raidedBefore);
    bool leftOnRoad = false;
    for (const auto& e : two.drainEvents()) leftOnRoad |= e.type == EventType::AmbushRepelled && e.flag;
    CHECK(leftOnRoad);
    CHECK(two.roadLootNear({20000, 0}, 1e9).has_value());
}

TEST(sleeping_equals_playing) {
    // Advancing 24h at once must give the same result as many small advances.
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;
    LogisticsSim a(g, b, 42), c(g, b, 42);
    for (auto* s : {&a, &c}) {
        s->threat().zones().push_back(raiderZone());
        s->threat().rebuild();
        s->dispatch(order("sanctuary", "depot", someCargo()));
        s->dispatch(order("depot", "sanctuary", someCargo(200, 2)));
    }
    a.advance(24.0);
    for (int i = 0; i < 96; ++i) c.advance(0.25);
    CHECK(sameState(a, c));
}

TEST(save_load_roundtrip_is_deterministic) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;
    LogisticsSim a(g, b, 99);
    a.threat().zones().push_back(raiderZone());
    a.threat().rebuild();
    a.addCheckpoint("c", 0.5);
    a.setZoneModifier("bridge_raiders", 0.8);
    a.dispatch(order("sanctuary", "depot", someCargo()));
    a.dispatch(order("depot", "sanctuary", someCargo(300, 1)));
    a.advance(1.7);

    ByteWriter w;
    a.save(w);

    LogisticsSim restored(g, b, 12345);
    restored.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(restored.load(r));
    CHECK(r.atEnd());
    CHECK(sameState(a, restored));
    CHECK(restored.threat().checkpoints().size() == 1);
    CHECK_NEAR(restored.threat().zones()[0].modifier, 0.8, 1e-12);

    a.advance(30.0);
    restored.advance(30.0);
    CHECK(sameState(a, restored));
}

// The plugin pumps the sim with the game clock. Time that passes between loading
// a save and the first pump (e.g. sleeping right after loading) must still be
// simulated, exactly as if the game had never been reloaded.
TEST(advance_to_game_time_survives_a_reload) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;

    LogisticsSim fresh(g, b, 7);
    CHECK(fresh.advanceTo(1000.0) == 0.0);  // a new sim adopts the game clock
    CHECK_NEAR(fresh.now(), 1000.0, 1e-12);

    LogisticsSim a(g, b, 7);
    a.threat().zones().push_back(raiderZone());
    a.threat().rebuild();
    a.advanceTo(1000.0);
    a.dispatch(order("sanctuary", "depot", someCargo()));
    CHECK_NEAR(a.advanceTo(1002.0), 2.0, 1e-12);

    ByteWriter w;
    a.save(w);
    LogisticsSim reloaded(g, b, 555);
    reloaded.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(reloaded.load(r));

    // The player sleeps 3 hours, then the first pump after the load arrives.
    CHECK_NEAR(reloaded.advanceTo(1005.0), 3.0, 1e-12);
    a.advanceTo(1005.0);
    CHECK(sameState(a, reloaded));

    CHECK(reloaded.advanceTo(1004.0) == 0.0);  // the clock never runs backwards
    CHECK_NEAR(reloaded.now(), 1005.0, 1e-12);
}

// The SOS hold follows how far the player is and how strong the escort is.
TEST(sos_hold_follows_player_distance_and_escort) {
    Balance b;  // run 373 u/s, walk 92.6, path 1.4, margin 1.1, hold clamped to [0.5, 12]

    // Sanctuary to Red Rocket (13282 units) at timescale 20: fast travel (walking the
    // straight line, as the game counts it) takes longer than running the road.
    CHECK_NEAR(sosTravelHours(b, 13282.0, 20.0), 13282.0 / 92.6 * 20.0 / 3600.0, 1e-9);
    CHECK(sosTravelHours(b, 13282.0, 20.0) > 13282.0 * 1.4 / 373.0 * 20.0 / 3600.0);
    CHECK_NEAR(sosTravelHours(b, -1.0, 20.0), b.sosUnknownTravelHours, 1e-12);
    // A slower clock (timescale 10) means fewer game hours for the same run.
    CHECK_NEAR(sosTravelHours(b, 50000.0, 10.0), sosTravelHours(b, 50000.0, 20.0) / 2.0, 1e-9);

    CHECK_NEAR(sosHoldHours(b, 1.0, 0.5), 1.65, 1e-12);  // even fight: the way there and more
    CHECK_NEAR(sosHoldHours(b, 1.0, 0.8), 1.98, 1e-12);  // strong escort holds longer
    CHECK_NEAR(sosHoldHours(b, 1.0, 0.1), 1.21, 1e-12);  // weak one: still enough to get there
    CHECK(sosHoldHours(b, 1.0, 0.0) >= 1.0);
    CHECK_NEAR(sosHoldHours(b, 0.0, 0.9), 0.5, 1e-12);   // player on the spot
    CHECK_NEAR(sosHoldHours(b, 50.0, 0.5), 12.0, 1e-12); // never past maxHoldHours

    // In the sim: the deadline moves to now + hold, and the caravan waits that long.
    RoadGraph g = makeGraph();
    Balance hot;
    hot.riskAversion = 0.0;
    hot.ambushPerHour.fill(1000.0);
    LogisticsSim sim(g, hot, 3);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    DispatchOrder strong = order("sanctuary", "depot", someCargo());
    strong.escortPower = 200.0;  // well above the raiders, so the hold is clearly over the minimum
    auto r = sim.dispatch(strong);
    CHECK(r);
    CHECK(!sim.setSOSDistance(r.id, 1000.0, 20.0).has_value());  // not under attack yet
    for (int i = 0; i < 100 && sim.caravan(r.id)->state != CaravanState::UnderAttack; ++i)
        sim.advance(0.01);
    CHECK(sim.caravan(r.id)->state == CaravanState::UnderAttack);
    const double winChance = sim.caravan(r.id)->winChance;

    const auto hold = sim.setSOSDistance(r.id, 60000.0, 20.0);
    CHECK(hold.has_value());
    CHECK_NEAR(*hold, sosHoldHours(hot, sosTravelHours(hot, 60000.0, 20.0), winChance), 1e-12);
    CHECK(*hold > 1.0);
    const double deadline = sim.caravan(r.id)->attackDeadline;
    CHECK_NEAR(deadline, sim.now() + *hold, 1e-12);

    sim.advance(*hold - 0.25);
    CHECK(sim.caravan(r.id) && sim.caravan(r.id)->state == CaravanState::UnderAttack &&
          sim.caravan(r.id)->attackDeadline == deadline);  // still waiting for the player
    sim.advance(0.5);
    const Caravan* after = sim.caravan(r.id);  // settled: gone, moving, or a new ambush
    CHECK(!after || after->state != CaravanState::UnderAttack || after->attackDeadline != deadline);
}

TEST(load_cancels_caravans_on_removed_roads) {
    RoadGraph g = makeGraph();
    Balance b;
    LogisticsSim a(g, b, 5);
    a.dispatch(order("sanctuary", "depot", someCargo()));
    a.advance(0.5);
    ByteWriter w;
    a.save(w);

    // A mod update removed the depot.
    RoadGraph g2;
    g2.addNode({"sanctuary", "", NodeKind::Settlement, {0, 0}, 0.0, "", ""});
    g2.addNode({"a", "", NodeKind::Junction, {20000, 0}, 0.0, "", ""});
    g2.addEdge("sanctuary", "a", RoadKind::Street);
    LogisticsSim restored(g2, b);
    ByteReader r(w.data());
    CHECK(restored.load(r));
    CHECK(restored.caravans().empty());
    bool cancelled = false;
    for (const auto& e : restored.drainEvents()) cancelled |= e.type == EventType::Cancelled;
    CHECK(cancelled);
}

TEST(corrupt_save_fails_cleanly) {
    RoadGraph g = makeGraph();
    Balance b;
    LogisticsSim a(g, b);
    a.dispatch(order("sanctuary", "depot", someCargo()));
    ByteWriter w;
    a.save(w);
    auto bytes = w.data();

    // Truncated at every length: never crash, always reject.
    for (std::size_t len = 0; len + 1 < bytes.size(); ++len) {
        LogisticsSim s(g, b);
        ByteReader r(bytes.data(), len);
        CHECK(!s.load(r));
        CHECK(s.caravans().empty());
    }
    // Future version is refused.
    auto future = bytes;
    future[4] = 99;
    LogisticsSim s(g, b);
    ByteReader r(future);
    CHECK(!s.load(r));
}

TEST(loot_expires) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;
    b.ambushPerHour = {1000, 1000, 1000, 1000, 1000, 1000};
    b.lootExpiryDays = 1.0;
    LogisticsSim sim(g, b, 3);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    auto r = sim.dispatch(order("sanctuary", "depot", someCargo()));
    sim.advance(2.0);
    CHECK(sim.resolveByPlayer(r.id, false, 0.0));
    CHECK(sim.loot().size() == 1);
    sim.advance(25.0);
    CHECK(sim.loot().empty());
    bool expired = false;
    for (const auto& e : sim.drainEvents()) expired |= e.type == EventType::LootExpired;
    CHECK(expired);
}

// ------------------------------------------------------------------ config

TEST(config_loads_and_reports_bad_entries) {
    const std::string roads = R"({
        // comments are allowed
        "nodes": [
            {"id": "s", "name": "Sanctuary", "kind": "settlement", "pos": [0, 0]},
            {"id": "b", "kind": "bridge", "pos": [100, 0]},
            {"id": "l", "kind": "lair", "pos": [200, 0], "faction": "raiders"},
            {"id": "bad", "kind": "volcano", "pos": [1, 1]},
            {"id": "s", "pos": [5, 5]}
        ],
        "edges": [
            {"a": "s", "b": "b", "road": "highway"},
            {"a": "b", "b": "l", "road": "dirt", "length": 500},
            {"a": "b", "b": "ghost"}
        ]
    })";
    RoadGraph g;
    ConfigReport rep;
    CHECK(loadRoads(roads, g, rep));
    CHECK(g.nodeCount() == 3);
    CHECK(g.edgeCount() == 2);
    CHECK(rep.errors.size() == 3);  // volcano, duplicate, ghost edge
    CHECK_NEAR(g.edge(1).length, 500.0, 1e-9);

    std::vector<InfluenceZone> zones;
    ConfigReport zrep;
    CHECK(loadZones(R"({"zones":[{"id":"z","faction":"gunners","center":[0,0],"radius":5000,"strength":3,
                                   "location":"Fallout4.esm|0x00012345"},
                                  {"id":"bad","faction":"x","center":[0,0],"strength":9}]})",
                    zones, zrep));
    CHECK(zones.size() == 1);
    CHECK(zrep.errors.size() == 1);
    CHECK(zones[0].location == "Fallout4.esm|0x00012345");
    // Kept through a save and load (load resets the runtime state of every zone).
    {
        RoadGraph lg = makeGraph();
        Balance lb;
        LogisticsSim s(lg, lb);
        s.threat().zones() = zones;
        ByteWriter w;
        s.save(w);
        ByteReader r(w.data());
        CHECK(s.load(r));
        CHECK(s.threat().zones()[0].location == "Fallout4.esm|0x00012345");
    }

    Balance bal;
    ConfigReport brep;
    CHECK(loadBalance(R"({"riskAversion": 1.5, "ambushPerHour": [0,1,2], "robot": {"capacity": 500}})",
                      bal, brep));
    CHECK_NEAR(bal.riskAversion, 1.5, 1e-12);
    CHECK_NEAR(bal.robot.capacity, 500.0, 1e-12);
    CHECK_NEAR(bal.ambushPerHour[5], 0.35, 1e-12);  // bad table ignored
    CHECK(brep.warnings.size() == 1);

    RoadGraph g2;
    ConfigReport bad;
    CHECK(!loadRoads("{not json", g2, bad));
    CHECK(!bad.ok());
}

TEST(checkpoint_set_stands_on_the_road_and_clear_of_objects) {
    // A road 600 wide running north; the node sits beside it on the verge.
    RoadSegment road{{0, -1000}, {0, 1000}, 300, 0, 10};
    RoadSegment overpass{{450, -1000}, {450, 1000}, 300, 1500, 1520};
    RoadSpot spot = roadSpotNear({450, 200}, 0, {road, overpass}, 10, 2000);
    CHECK(spot.found);
    CHECK_NEAR(spot.pos.x, 0, 1e-6);
    CHECK_NEAR(spot.pos.y, 200, 1e-6);
    CHECK_NEAR(spot.heading, 0, 1e-6);
    CHECK_NEAR(spot.halfWidth, 300, 1e-6);
    CHECK_NEAR(roadSpotNear({450, 200}, 0, {road}, 170, 2000).heading, 180, 1e-6);  // the way the hint runs
    CHECK(!roadSpotNear({5000, 0}, 0, {road}, 0, 2000).found);
    // Past the end of a piece, the spot stays on the piece; a road running east.
    RoadSpot end = roadSpotNear({-300, 1500}, 0, {road, {{0, 2000}, {1000, 2000}, 376, 0, 10}}, 90, 2000);
    CHECK(end.found && std::abs(end.pos.y - 2000) < 1e-6 && std::abs(end.heading - 90) < 1e-6);
    CHECK_NEAR(end.halfWidth, 376, 1e-6);
    // Near the end of a road the set never slides past it.
    RoadSpot dead = roadSpotNear({100, -100}, 0, {{{0, -1000}, {0, 0}, 376, 0, 10}}, 0, 2000);
    CHECK(std::ranges::find(dead.slides, 200.0) == dead.slides.end());
    CHECK(std::ranges::find(dead.slides, -600.0) != dead.slides.end());

    // A barricade on the road (stretched with the asphalt) and a wall on the shoulder
    // (kept 120 beyond the edge), both on the right with nothing in the way.
    const std::vector<SetPiece> layout{{0x1E02, 150, 150, 0, 0}, {0x72A0C, 420, 0, 90, 0}};
    const std::vector<PieceShape> shapes{{100, 25, 0, 0, 80}, {120, 30, 0, 0, 70}};
    const std::vector<Vec2> guards{{330, 40}};
    SetPlan plan = planCheckpointSet(spot, 0, layout, shapes, {}, guards, 300);
    CHECK(!plan.mirrored && plan.pieces.size() == 2 && plan.pieces[0].placed && plan.pieces[1].placed);
    CHECK_NEAR(plan.pieces[0].pos.x, 150, 1e-6);
    CHECK_NEAR(plan.pieces[0].pos.y, 350, 1e-6);
    CHECK_NEAR(plan.pieces[1].pos.x, 420, 1e-6);
    CHECK_NEAR(plan.pieces[1].heading, 90, 1e-6);
    CHECK(plan.guards.size() == 1);
    RoadSpot wide = spot;
    wide.halfWidth = 600;
    SetPlan widePlan = planCheckpointSet(wide, 0, layout, shapes, {}, guards, 300);
    CHECK_NEAR(widePlan.pieces[0].pos.x, 300, 1e-6);
    CHECK_NEAR(widePlan.pieces[1].pos.x, 720, 1e-6);

    // A building on the right shoulder: the nest goes to the left, mirrored.
    Footprint diner{{700, 200}, 350, 600, 0, -20, 400};
    SetPlan left = planCheckpointSet(spot, 0, layout, shapes, {diner}, guards, 300);
    CHECK(left.mirrored && left.pieces[1].placed);
    CHECK_NEAR(left.pieces[1].pos.x, -420, 1e-6);
    CHECK_NEAR(left.pieces[1].heading, 270, 1e-6);
    CHECK(left.guards[0].x < 0);
    // Something hanging high above (wires, a sign) does not count.
    Footprint wires{{420, 200}, 400, 400, 0, 600, 650};
    CHECK(!planCheckpointSet(spot, 0, layout, shapes, {wires}, guards, 300).mirrored);

    // A small crate in the way on both shoulders: the set slides along the road.
    Footprint crateR{{420, 200}, 40, 40, 0, 0, 60};
    Footprint crateL{{-420, 200}, 40, 40, 0, 0, 60};
    SetPlan nudged = planCheckpointSet(spot, 0, layout, shapes, {crateR, crateL}, guards, 300);
    CHECK(!nudged.mirrored && nudged.pieces[1].placed);
    CHECK_NEAR(nudged.pieces[1].pos.x, 420, 1e-6);
    CHECK(std::abs(nudged.pieces[1].pos.y - 200) >= 176 - 1e-6);  // clear of the crate
    // Walled in on both sides: the wall stands on the asphalt's edge, not in anything.
    Footprint wallR{{800, 200}, 450, 900, 0, 0, 400};
    Footprint wallL{{-800, 200}, 450, 900, 0, 0, 400};
    SetPlan boxed = planCheckpointSet(spot, 0, layout, shapes, {wallR, wallL}, guards, 300);
    CHECK(boxed.pieces[0].placed && boxed.pieces[1].placed && std::abs(boxed.pieces[1].pos.x) <= 300);
    // Walled in right up to the centre line: left out rather than built into a wall.
    Footprint fullR{{500, 200}, 480, 2000, 0, 0, 400};
    Footprint fullL{{-500, 200}, 480, 2000, 0, 0, 400};
    CHECK(!planCheckpointSet(spot, 0, layout, shapes, {fullR, fullL}, guards, 300).pieces[1].placed);

    // A hollow building on the right (four thin walls, as the esm has them): no piece
    // or guard goes through a wall into it, even when the left shoulder costs a nudge.
    const std::vector<Footprint> hollow{{{450, 0}, 5, 700, 0, 0, 300},   {{900, 0}, 5, 700, 0, 0, 300},
                                        {{675, 700}, 225, 5, 0, 0, 300}, {{675, -700}, 225, 5, 0, 0, 300},
                                        {{-440, 200}, 40, 40, 0, 0, 60}};
    SetPlan outside = planCheckpointSet(spot, 0, layout, shapes, hollow, guards, 300);
    CHECK(outside.pieces[1].placed && outside.pieces[1].pos.x < 445);
    CHECK(outside.guards[0].x < 445);

    // A building front (300 tall) just off the right shoulder: the wall keeps a
    // walkway of 150 clear before it (its door stays reachable).
    Footprint front{{560, 0}, 5, 2000, 0, 0, 300};
    SetPlan walkway = planCheckpointSet(spot, 0, layout, shapes, {front}, guards, 300);
    CHECK(walkway.pieces[1].placed);
    CHECK(walkway.pieces[1].pos.x < 0 || walkway.pieces[1].pos.x + 30 <= 560 - 5 - 150 + 1e-6);

    // A fence line of three panels: with both ends cut, the middle one would stand alone,
    // so it is left out too; with one end cut, the other two still make a line.
    {
        RoadSpot straight;
        straight.found = true;
        straight.halfWidth = 300;
        straight.slides = {0.0};
        const std::vector<SetPiece> fence{{0x72A0C, 440, 0, 90, 0}, {0x72A0C, 440, -155, 90, 0}, {0x72A0C, 440, 155, 90, 0}};
        const std::vector<PieceShape> panel(3, PieceShape{60, 15, 0, 0, 100});
        const Footprint below{{440, -1076}, 2000, 1000, 0, 0, 150};  // low walls up to the middle panel
        const Footprint above{{440, 1076}, 2000, 1000, 0, 0, 150};
        SetPlan whole = planCheckpointSet(straight, 0, fence, panel, {}, {}, 300);
        CHECK(whole.pieces[0].placed && whole.pieces[1].placed && whole.pieces[2].placed);
        SetPlan oneEnd = planCheckpointSet(straight, 0, fence, panel, {below}, {}, 300);
        CHECK(oneEnd.pieces[0].placed && oneEnd.pieces[2].placed);  // the cut end may move, the rest stand
        SetPlan bothEnds = planCheckpointSet(straight, 0, fence, panel, {below, above}, {}, 300);
        CHECK(!bothEnds.pieces[1].placed && !bothEnds.pieces[2].placed);
        CHECK(!bothEnds.pieces[0].placed);  // no lone panel
    }

    // A slot with variants: each site gets one of them, always the same one, and the
    // sites do not all look alike.
    Balance vb;
    ConfigReport vrep;
    CHECK(loadBalance(R"({"checkpointTiers": [{"name": "T", "built": [
        {"form": ["0x1E02", "0x1E03", "0x1E07"], "x": 1}, {"form": "0x72A0C"}]}]})", vb, vrep));
    const auto& slots = vb.checkpointTiers[0].built;
    CHECK(slots.size() == 2 && slots[0].form == 0x1E02 && slots[0].variants.size() == 2 && slots[1].variants.empty());
    CHECK(slots[0].formAt("drumlin_diner", 0) == slots[0].formAt("drumlin_diner", 0));
    CHECK(slots[1].formAt("drumlin_diner", 1) == 0x72A0C);
    std::set<std::uint32_t> seen;
    for (const char* site : {"a", "b", "c", "d", "e", "f", "g", "h"}) seen.insert(slots[0].formAt(site, 0));
    CHECK(seen.size() >= 2);

    // A faction's own look: its soldiers and swapped pieces.
    CHECK(loadBalance(R"({"checkpointFactions": {"gunners": {"soldier": "0x22B62F", "swap": {"0x16BD74": "0"}}}})", vb, vrep));
    CHECK(vb.checkpointFaction("Gunners") && vb.checkpointFaction("Gunners")->soldier == 0x22B62F);
    CHECK(vb.checkpointFaction("gunners")->swaps.size() == 1 && vb.checkpointFaction("gunners")->swaps[0].second == 0);
    CHECK(!vb.checkpointFaction("raiders"));
    Balance db;
    CHECK(loadBalance(R"({"checkpointFactions": {"mirelurks": {"soldier": "0x1", "nest": true,
        "dressing": ["0x0017184E", "0x0017184F"]}}})", db, vrep));
    CHECK(db.checkpointFaction("mirelurks") && db.checkpointFaction("mirelurks")->nest &&
          db.checkpointFaction("mirelurks")->dressing.size() == 2);

    // road_pieces.json
    std::vector<std::uint32_t> forms;
    ConfigReport rep;
    CHECK(loadRoadPieces(R"(// c
        {"roadPieces": [{"form": "0x00060657", "edid": "DirtRoadCurveLeft01"}, {"edid": "x"}]})", forms, rep));
    CHECK(forms.size() == 1 && forms[0] == 0x60657);
    // site_refs.json
    std::unordered_map<std::string, SiteRefs> sites;
    CHECK(loadSiteRefs(R"({"a": {"roads": [[0,0,100,0,376,1,2]], "obstacles": [[5,6,10,20,90,0,50],[1]]}})", sites, rep));
    CHECK(sites.size() == 1 && sites["a"].roads.size() == 1 && sites["a"].obstacles.size() == 1);
    CHECK_NEAR(sites["a"].roads[0].b.x, 100, 1e-9);
    CHECK_NEAR(sites["a"].obstacles[0].heading, 90, 1e-9);
}

TEST(gunner_checkpoints_detours_capture_scuttle_and_feints) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;
    b.enemyRoadside = 0.0;  // crossroads only here (roadside posts: own test)
    for (auto& d : b.doctrines) {
        d.attackPerDay = 0.0;
        if (d.faction == "gunners") d.postScuttle = 0.0;  // they never blow it up here
    }
    InfluenceZone gz;
    gz.id = "c_gunners";
    gz.faction = "gunners";
    gz.center = {60000, 0};
    gz.radius = 15000;
    gz.strength = 3.0;
    auto route = [&](LogisticsSim& sim) {
        std::vector<std::string> path;
        const auto r = sim.planRoute("sanctuary", "depot", CarrierKind::Brahmin);
        for (const auto& s : r->steps) path.push_back(g.node(s.to).id);
        return path;
    };
    auto has = [](const std::vector<std::string>& v, const char* id) { return std::find(v.begin(), v.end(), id) != v.end(); };
    auto drained = [](LogisticsSim& sim, EventType t) {
        int n = 0;
        for (const auto& e : sim.drainEvents()) n += e.type == t ? 1 : 0;
        return n;
    };

    // A post at the bridge: its roads get dangerous; convoys go round by the north
    // road (1.5 x the time) unless the detour is allowed less.
    LogisticsSim sim(g, b, 5);
    const EdgeIndex abEdge = g.edgesAt(g.find("a"))[1];
    CHECK(sim.threat().edgeThreat(abEdge) == 0.0);
    CHECK(sim.addEnemyPost("bridge", "gunners", 0));
    CHECK(!sim.addEnemyPost("bridge", "gunners", 0) && !sim.addCheckpoint("bridge"));  // one post per node
    CHECK(sim.threat().edgeThreat(abEdge) > 1.0);
    CHECK(sim.postAt("bridge") && sim.postAt("bridge")->faction == "gunners");
    CHECK(chokepointReport(sim, g).find("[ENEMY] Old Bridge") == std::string::npos);
    sim.discoverGround(g.node(g.find("bridge")).pos);
    CHECK(chokepointReport(sim, g).find("[ENEMY] Old Bridge (gunners)") != std::string::npos);
    CHECK(!has(route(sim), "bridge") && has(route(sim), "n1"));
    b.enemyPostDetour = 1.2;
    CHECK(has(route(sim), "bridge"));  // too far round: push through
    b.enemyPostDetour = 1.5;
    CHECK(sim.orderTargets(LogisticsSim::OrderKind::Post, {0, 0}).at(0) == "bridge");

    // Taking it by order: it is ours, manned by survivors up to the tier's troops.
    sim.returnTroops(40.0);
    const auto battle = sim.sendOrder(LogisticsSim::OrderKind::Post, "bridge", 30.0, 0.0, BattlePlan::Frontal);
    CHECK(battle.has_value());
    CHECK(!sim.sendOrder(LogisticsSim::OrderKind::Post, "bridge", 5.0, 0.0, BattlePlan::Frontal));  // under way
    sim.advance(24.0);
    CHECK(sim.postAt("bridge") && sim.postAt("bridge")->faction.empty());
    CHECK(sim.postAt("bridge")->troops <= b.checkpointTiers[0].troops + 1e-9);
    CHECK(drained(sim, EventType::CheckpointCaptured) == 1);
    CHECK(sim.warTight("gunners") && !sim.warTight("raiders"));
    CHECK(sim.threat().edgeThreat(abEdge) == 0.0);
    // Blowing it up: gone, its soldiers back in the pool.
    const double pool = sim.manpower();
    const double posted = sim.postAt("bridge")->troops;
    CHECK(sim.scuttleCheckpoint("bridge") && !sim.postAt("bridge"));
    CHECK_NEAR(sim.manpower(), pool + posted, 1e-9);
    CHECK(drained(sim, EventType::CheckpointScuttled) == 1);
    CHECK(!sim.scuttleCheckpoint("bridge"));

    // The player clears one in 3D by himself: ours but empty (nobody mans it yet: no cover).
    CHECK(sim.addEnemyPost("n1", "gunners", 1));
    CHECK(sim.postClearedByPlayer("n1") && sim.postAt("n1")->faction.empty());
    CHECK(sim.postAt("n1")->troops == 0.0 && sim.postAt("n1")->unclaimed && !sim.postAt("n1")->manned());
    LogisticsSim empty(g, b, 6);
    CHECK(empty.addEnemyPost("n1", "gunners", 0));
    CHECK(empty.postClearedByPlayer("n1") && empty.postAt("n1") && empty.postAt("n1")->unclaimed);
    // Its soldiers killed by others (mirelurks of the place), none by us: a wreck, not ours.
    LogisticsSim overrun(g, b, 8);
    overrun.returnTroops(20.0);
    CHECK(overrun.addEnemyPost("n1", "gunners", 1));
    drained(overrun, EventType::EnemyPostGone);
    const double poolBefore = overrun.manpower();
    CHECK(overrun.postOverrunInGame("n1") && !overrun.postAt("n1"));
    CHECK(drained(overrun, EventType::EnemyPostGone) == 1);
    CHECK_NEAR(overrun.manpower(), poolBefore, 1e-9);
    CHECK(!overrun.postOverrunInGame("n1"));

    // They build by themselves inside their sector; when the war is tight, forward too;
    // cut off from their sector, a post withers and goes.
    b.enemyPostPerDay = 100.0;
    LogisticsSim war(g, b, 7);
    war.threat().zones().push_back(gz);
    war.updateZoneActivity();
    war.threat().rebuild();
    war.advance(24.0);
    CHECK(war.threat().enemyPosts().size() == 1 && war.postAt("c") && war.postAt("c")->faction == "gunners");
    CHECK(drained(war, EventType::EnemyPostBuilt) == 1);
    war.returnTroops(30.0);
    CHECK(war.orderRaid(0, 10.0, 0.0, BattlePlan::HitAndRun));
    war.advance(12.0);
    CHECK(war.warTight("gunners"));
    war.advance(24.0);
    CHECK(war.threat().enemyPosts().size() >= 2);  // forward: the bridge or the north road
    b.enemyPostPerDay = 0.0;
    war.threat().zones()[0].playerHeld = true;
    war.advance(24.0 * 6.0);  // tier 1 (strength 1.5) at 0.25 a day
    CHECK(war.threat().enemyPosts().empty());

    // A post of ours in a sector the Gunners retake becomes theirs.
    LogisticsSim lost(g, b, 8);
    lost.threat().zones().push_back(gz);
    lost.threat().zones()[0].playerHeld = true;
    lost.updateZoneActivity();
    lost.returnTroops(10.0);
    CHECK(lost.addCheckpoint("c", 1.0, 2.0));
    CHECK(lost.withdrawZone(0));
    CHECK(lost.postAt("c") && lost.postAt("c")->faction == "gunners");
    bool takenOver = false;
    for (const auto& e : lost.drainEvents()) takenOver |= e.type == EventType::CheckpointLost && e.flag;
    CHECK(takenOver);

    // A feint draws them from their other sectors for a while, less once they know it.
    LogisticsSim feint(g, b, 9);
    feint.threat().zones().push_back(gz);
    InfluenceZone other = gz;
    other.id = "north_gunners";
    other.center = {40000, 30000};
    feint.threat().zones().push_back(other);
    feint.updateZoneActivity();
    feint.returnTroops(60.0);
    const double before = feint.forecastOrder(LogisticsSim::OrderKind::Assault, "north_gunners", 10.0, 0.0, BattlePlan::Frontal);
    CHECK(feint.sendOrder(LogisticsSim::OrderKind::Diversion, "c_gunners", 20.0, 0.0, BattlePlan::HitAndRun, LogisticsSim::OrderIssuer::Simulation));
    feint.advance(6.0);
    const double drawn = feint.diversionAgainst("gunners", 1);
    CHECK(drawn > 0.0 && feint.diversionAgainst("gunners", 0) == 0.0 && feint.diversionAgainst("raiders", 1) == 0.0);
    CHECK(feint.forecastOrder(LogisticsSim::OrderKind::Assault, "north_gunners", 10.0, 0.0, BattlePlan::Frontal) >= before);
    CHECK(drained(feint, EventType::DiversionDrawn) == 1);
    feint.advance(b.diversionHours);
    CHECK(feint.diversionAgainst("gunners", 1) == 0.0);
    CHECK(feint.sendOrder(LogisticsSim::OrderKind::Diversion, "c_gunners", 20.0, 0.0, BattlePlan::HitAndRun, LogisticsSim::OrderIssuer::Simulation));
    feint.advance(6.0);
    CHECK(feint.diversionAgainst("gunners", 1) < drawn);  // they learn the trick

    // Saved: their posts, the tight war, the feints.
    LogisticsSim saved(g, b, 10);
    saved.threat().zones().push_back(gz);
    CHECK(saved.addEnemyPost("bridge", "gunners", 2));
    saved.returnTroops(5.0);
    CHECK(saved.orderRaid(0, 5.0, 0.0, BattlePlan::HitAndRun));
    saved.advance(12.0);
    ByteWriter w;
    saved.save(w);
    LogisticsSim restored(g, b, 11);
    restored.threat().zones().push_back(gz);
    ByteReader r(w.data());
    CHECK(restored.load(r) && r.atEnd());
    CHECK(restored.postAt("bridge") && restored.postAt("bridge")->faction == "gunners");
    CHECK(restored.postAt("bridge")->zone == 0);
    CHECK_NEAR(restored.postAt("bridge")->strength, b.checkpointTiers[2].strength, 1e-9);
    CHECK(restored.warTight("gunners") == saved.warTight("gunners"));
    CHECK(restored.threat().edgeThreat(abEdge) == saved.threat().edgeThreat(abEdge));
}

TEST(creatures_ghouls_mirelurks_deathclaws_forged) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;
    auto zone = [](const char* id, const char* faction, Vec2 c, double strength) {
        InfluenceZone z;
        z.id = id;
        z.faction = faction;
        z.center = c;
        z.radius = 15000;
        z.strength = strength;
        return z;
    };

    // Ghouls beat a convoy: the cargo stays on the road, nobody's lair gets it.
    LogisticsSim sim(g, b, 21);
    sim.threat().zones().push_back(zone("lex_ghouls", "ghouls", {40000, 0}, 5.0));
    sim.threat().rebuild();
    auto o = order("sanctuary", "depot", someCargo());
    o.escortPower = 0.0;
    CHECK(sim.dispatch(o));
    bool raided = false;
    for (int h = 0; h < 48 && !raided; ++h) {
        sim.advance(1.0);
        for (const auto& e : sim.drainEvents()) raided |= e.type == EventType::Raided && e.node == kInvalidNode;
    }
    CHECK(raided);
    const auto heap = sim.roadLootNear({40000, 0}, 30000.0);
    CHECK(heap.has_value());
    Vec2 where;
    CHECK(!sim.takeRoadLoot(*heap, 100.0, &where).empty());
    CHECK(!sim.roadLootNear({40000, 0}, 30000.0));

    // Night: from 20:00 to 06:00 game time.
    CHECK(sim.isNight(22.0) && sim.isNight(24.0 * 3 + 2.0) && !sim.isNight(12.0) && !sim.isNight(24.0 + 6.0));

    // A ghoul sector we took creeps back to them, unless a post of ours stands in it.
    LogisticsSim drift(g, b, 22);
    drift.threat().zones().push_back(zone("lex_ghouls", "ghouls", {40000, 0}, 4.0));
    drift.threat().zones()[0].playerHeld = true;
    drift.threat().zones()[0].modifier = b.doctrine("ghouls").residual;
    drift.threat().rebuild();
    LogisticsSim guarded = drift;
    guarded.returnTroops(5.0);
    CHECK(guarded.addCheckpoint("bridge", 1.0, 2.0));
    drift.advance(24.0 * 3.0);
    CHECK(drift.threat().zones()[0].playerHeld);
    drift.advance(24.0 * 3.0);  // 0.2 + 0.1 a day reaches 0.6 on day 4
    CHECK(!drift.threat().zones()[0].playerHeld);
    bool back = false;
    for (const auto& e : drift.drainEvents()) back |= e.type == EventType::ZoneReinfested;
    CHECK(back);
    guarded.advance(24.0 * 6.0);
    CHECK(guarded.threat().zones()[0].playerHeld);
    // They never counterattack nor build posts.
    CHECK(b.doctrine("ghouls").attackPerDay == 0.0 && b.doctrine("ghouls").postsCalm == 0.0);

    // 3D morale: Gunners who got away regroup in their nearest sector; raiders mostly
    // scatter (half); creatures never flee.
    LogisticsSim fled(g, b, 27);
    fled.threat().zones().push_back(zone("q_gunners", "gunners", {40000, 0}, 4.0));
    fled.threat().zones().push_back(zone("r_raiders", "raiders", {60000, 0}, 4.0));
    fled.threat().zones().push_back(zone("lex_ghouls", "ghouls", {20000, 0}, 4.0));
    fled.threat().zones()[0].modifier = 0.5;
    fled.threat().zones()[1].modifier = 0.5;
    CHECK(fled.enemyFled("gunners", {30000, 0}, 3) == 0);
    CHECK_NEAR(fled.threat().zones()[0].modifier, 0.5 + 3 * b.fledStrength, 1e-9);
    CHECK(fled.enemyFled("raiders", {30000, 0}, 4) == 1);
    CHECK_NEAR(fled.threat().zones()[1].modifier, 0.5 + 4 * b.fledStrength * 0.5, 1e-9);
    CHECK(fled.enemyFled("ghouls", {20000, 0}, 3) == -1);
    CHECK(fled.enemyFled("supermutants", {0, 0}, 2) == -1);  // no sector of theirs

    // Mirelurk nests multiply while nobody burns them out.
    LogisticsSim nests(g, b, 23);
    nests.threat().zones().push_back(zone("river_lurks", "mirelurks", {40000, 0}, 2.0));
    nests.updateZoneActivity();
    const double before = nests.threat().zones()[0].modifier;
    nests.advance(24.0 * 4.0);
    CHECK(nests.threat().zones()[0].modifier > before + 0.15);

    // Deathclaws roam: their sector moves to a crossroads, is never an order target,
    // and its place is saved.
    LogisticsSim roam(g, b, 24);
    roam.threat().zones().push_back(zone("deathclaws", "deathclaws", {0, 0}, 5.0));
    roam.updateZoneActivity();
    roam.advance(1.0);
    bool onNode = false;
    for (NodeIndex n = 0; n < g.nodeCount(); ++n)
        onNode |= distance(g.node(n).pos, roam.threat().zones()[0].center) < 1.0 && g.node(n).kind != NodeKind::Settlement;
    CHECK(onNode);
    CHECK(roam.orderTargets(LogisticsSim::OrderKind::Assault, {0, 0}).empty());
    roam.returnTroops(10.0);
    CHECK(!roam.orderAssault(0, 10.0, 0.0, BattlePlan::Frontal));
    ByteWriter w;
    roam.save(w);
    LogisticsSim restored(g, b, 25);
    restored.threat().zones().push_back(zone("deathclaws", "deathclaws", {0, 0}, 5.0));
    ByteReader r(w.data());
    CHECK(restored.load(r) && r.atEnd());
    CHECK(distance(restored.threat().zones()[0].center, roam.threat().zones()[0].center) < 1e-6);

    // The Forged burn part of what they take; the rest goes to their lair as usual.
    RoadGraph fg = makeGraph();
    fg.addNode({"forge", "Ironworks", NodeKind::Lair, {40000, 5000}, 0.0, "", "forged"});
    fg.addEdge("bridge", "forge", RoadKind::Dirt);
    LogisticsSim forged(fg, b, 26);
    forged.threat().zones().push_back(zone("forged", "forged", {40000, 0}, 5.0));
    forged.threat().rebuild();
    auto fo = order("sanctuary", "depot", someCargo(1000, 10));
    fo.escortPower = 0.0;
    std::uint32_t taken = 0;
    for (int convoy = 0; convoy < 20 && taken == 0; ++convoy) {  // until one is beaten
        CHECK(forged.dispatch(fo));
        for (int h = 0; h < 24 && taken == 0; ++h) {
            forged.advance(1.0);
            for (const auto& e : forged.drainEvents())
                if (e.type == EventType::Raided) taken = e.cargo.countOf(CargoCategory::Ammo) + 1;
        }
    }
    CHECK(taken > 0 && taken < 1000 * 0.75);  // about half of what survived the road burnt
    CHECK(!forged.loot().empty() && forged.loot()[0].lair == fg.find("forge"));
}

TEST(armies_lose_men_on_the_march) {
    RoadGraph g = makeGraph();
    using K = LogisticsSim::OrderKind;
    for (const double mult : {1.0, 0.0}) {
        Balance b;
        b.riskAversion = 0.0;
        for (auto& d : b.doctrines) d.attackPerDay = 0.0;
        b.ambushPerHour = {0, 0, 0, 0, 0, 0};
        b.attritionPerHour = {0.2, 0.2, 0.2, 0.2, 0.2, 0.2};
        b.marchAttrition = mult;
        LogisticsSim sim(g, b, 35);
        sim.threat().zones().push_back(raiderZone());
        sim.threat().rebuild();
        sim.setOwnedSettlements({"sanctuary"});
        sim.returnTroops(30.0);
        sim.learnSector(sim.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
        const auto march = sim.startMarch(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Frontal);
        CHECK(march && *march > 0);
        sim.advance(0.5);
        const Caravan* c = sim.caravan(*march);
        CHECK(c != nullptr);
        if (!c) continue;
        if (mult > 0.0) CHECK(c->escortTroops < 20.0 - 1e-6 && c->escortTroops > 15.0);
        else CHECK_NEAR(c->escortTroops, 20.0, 1e-9);
    }
}

TEST(a_battle_scene_says_where_our_men_are_and_how_far_it_went) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    b.ambushPerHour = {0, 0, 0, 0, 0, 0};
    LogisticsSim sim(g, b, 31);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary"});
    sim.returnTroops(30.0);
    CHECK(!sim.battleScene(12345));
    using K = LogisticsSim::OrderKind;
    std::uint32_t at = 0;
    sim.learnSector(sim.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    CHECK(sim.startMarch(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Frontal, &at).has_value());
    std::uint32_t battle = 0;
    for (int h = 0; h < 30 && battle == 0; ++h) {
        sim.advance(1.0);
        for (const auto& e : sim.drainEvents())
            if (e.type == EventType::MarchArrived) battle = e.battle;
    }
    CHECK(battle > 0);
    const auto s0 = sim.battleScene(battle);
    CHECK(s0.has_value());
    if (!s0) return;
    // our side is toward Sanctuary, where the army marched from
    const Vec2 p = sim.battle(battle)->pos;
    const Vec2 home = g.node(g.find("sanctuary")).pos;
    double want = std::atan2(home.x - p.x, home.y - p.y) * 180.0 / 3.14159265358979323846;
    if (want < 0.0) want += 360.0;
    CHECK_NEAR(s0->ourHeading, want, 1e-6);
    CHECK(s0->progress >= 0.0 && s0->progress <= 1.0);
    // rounds go on: it only goes further, and the dead are counted
    double last = s0->progress;
    for (int h = 0; h < 4; ++h) {
        sim.advance(1.0);
        const auto s = sim.battleScene(battle);
        if (!s) break;  // over
        CHECK(s->progress >= last - 1e-9);
        CHECK(s->oursLost >= 0.0 && s->theirsLost >= 0.0);
        CHECK(s->round >= s0->round);
        last = s->progress;
    }
}

TEST(armies_march_and_battles_in_3d) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    b.ambushPerHour = {0, 0, 0, 0, 0, 0};  // no ambush on the way here
    LogisticsSim sim(g, b, 31);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary"});
    sim.returnTroops(30.0);

    // The order marches from Sanctuary to the raiders' lair; nothing is fought yet.
    using K = LogisticsSim::OrderKind;
    CHECK(sim.orderTargetNode(K::Assault, "bridge_raiders") == g.find("lair"));
    std::uint32_t at = 99;
    sim.learnSector(sim.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto march = sim.startMarch(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Frontal, &at);
    CHECK(march && *march > 0 && at == 0);
    CHECK_NEAR(sim.manpower(), 10.0, 1e-9);
    CHECK(sim.battles().empty() && sim.caravan(*march) && sim.caravan(*march)->march);
    bool departed = false;
    for (const auto& e : sim.drainEvents()) departed |= e.type == EventType::Departed && e.march;
    CHECK(departed);

    // Saved on the way, it is still an army after a load.
    ByteWriter w;
    sim.save(w);
    LogisticsSim restored(g, b, 32);
    restored.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(restored.load(r) && r.atEnd());
    CHECK(restored.caravan(*march) && restored.caravan(*march)->march &&
          restored.caravan(*march)->marchTarget == "bridge_raiders");

    // On arrival the battle starts with the men who made it.
    sim.advance(1.0);
    CHECK(sim.battles().empty());
    std::uint32_t battle = 0;
    for (int h = 0; h < 24 && battle == 0; ++h) {
        sim.advance(1.0);
        for (const auto& e : sim.drainEvents())
            if (e.type == EventType::MarchArrived) battle = e.battle;
    }
    CHECK(battle > 0);
    CHECK(!sim.caravan(*march));

    // With no settlement to march from, the old way: at once.
    LogisticsSim direct(g, b, 33);
    direct.threat().zones().push_back(raiderZone());
    direct.threat().rebuild();
    direct.returnTroops(30.0);
    at = 0;
    direct.learnSector(direct.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto none = direct.startMarch(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Frontal, &at);
    CHECK(none && *none == 0 && at > 0 && direct.battle(at));

    // A battle the player fights in 3D waits for him, then takes his result.
    LogisticsSim fight(g, b, 34);
    fight.threat().zones().push_back(raiderZone());
    fight.threat().rebuild();
    fight.returnTroops(30.0);
    fight.learnSector(fight.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto id = fight.sendOrder(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Frontal);
    CHECK(id && fight.takeBattle3D(*id));
    fight.advance(5.0);
    CHECK(fight.battle(*id) && fight.battle(*id)->round == 0 && fight.battle(*id)->playerPresent);
    const double enemy = fight.battle(*id)->enemy;
    CHECK(fight.resolveBattle3D(*id, 3.0, enemy, 1));
    fight.advance(0.5);
    CHECK(!fight.battle(*id) && fight.threat().zones()[0].playerHeld);
    // He leaves halfway: the rounds go on with what is left.
    LogisticsSim left(g, b, 35);
    left.threat().zones().push_back(raiderZone());
    left.threat().rebuild();
    left.returnTroops(30.0);
    left.learnSector(left.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto id2 = left.sendOrder(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Frontal);
    CHECK(id2 && left.takeBattle3D(*id2));
    const double before = left.battle(*id2)->enemy;
    CHECK(left.resolveBattle3D(*id2, 1.0, before / 2.0, 0));
    CHECK(left.battle(*id2) && !left.battle(*id2)->in3D && std::abs(left.battle(*id2)->enemy - before / 2.0) < 1e-9);
    left.advance(2.0);
    CHECK(!left.battle(*id2) || left.battle(*id2)->round > 0);
}

TEST(night_raid_waits_for_dark_and_3d_losses_show_at_once) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    b.ambushPerHour = {0, 0, 0, 0, 0, 0};
    using K = LogisticsSim::OrderKind;

    // Ordered at noon: no round until 20:00, then the fight.
    LogisticsSim sim(g, b, 41);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.returnTroops(30.0);
    sim.advance(12.0);
    sim.learnSector(sim.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto id = sim.sendOrder(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::NightRaid);
    CHECK(id && sim.battle(*id) && sim.waitingForDark(*sim.battle(*id)));
    sim.advance(7.5);  // 19:30
    CHECK(sim.battle(*id) && sim.battle(*id)->round == 0);
    sim.advance(1.0);  // 20:30
    CHECK(!sim.battle(*id) || sim.battle(*id)->round > 0);
    // A frontal assault by day does not wait.
    LogisticsSim day(g, b, 42);
    day.threat().zones().push_back(raiderZone());
    day.threat().rebuild();
    day.returnTroops(30.0);
    day.advance(12.0);
    day.learnSector(day.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto id2 = day.sendOrder(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Frontal);
    CHECK(id2 && !day.waitingForDark(*day.battle(*id2)));

    // The player opens fire while they lie low: they go in now, frontal.
    LogisticsSim go(g, b, 45);
    go.threat().zones().push_back(raiderZone());
    go.threat().rebuild();
    go.returnTroops(30.0);
    go.advance(12.0);
    go.learnSector(go.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto gid = go.sendOrder(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::NightRaid);
    CHECK(gid && go.goInNow(*gid));
    CHECK(!go.waitingForDark(*go.battle(*gid)) && go.battle(*gid)->plan == BattlePlan::Frontal);
    CHECK(!go.goInNow(*gid));
    go.advance(1.5);
    CHECK(!go.battle(*gid) || go.battle(*gid)->round > 0);

    // He clears the sector first: the men walk in and hold it, no round fought.
    LogisticsSim clear(g, b, 46);
    clear.threat().zones().push_back(raiderZone());
    clear.threat().rebuild();
    clear.returnTroops(30.0);
    clear.advance(12.0);
    clear.learnSector(clear.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto cid = clear.sendOrder(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::NightRaid);
    CHECK(cid && clear.zoneClearMethod(0) > 0);
    CHECK(clear.zoneEmptied(0));
    CHECK(clear.threat().zones()[0].playerHeld && !clear.threat().zones()[0].vacant);
    CHECK_NEAR(clear.threat().zones()[0].garrison, 20.0, 1e-9);
    CHECK_NEAR(clear.manpower(), 10.0, 1e-9);
    clear.advance(1.0);
    CHECK(!clear.battle(*cid));

    // In 3D: the dead count at once; the result adds only what came after.
    LogisticsSim fight(g, b, 43);
    fight.threat().zones().push_back(raiderZone());
    fight.threat().rebuild();
    fight.returnTroops(30.0);
    fight.learnSector(fight.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto f = fight.sendOrder(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Frontal);
    CHECK(f && !fight.battle3DLosses(*f, 1.0, 0.0));  // not in 3D yet
    CHECK(fight.takeBattle3D(*f));
    const double enemy = fight.battle(*f)->enemy;
    CHECK(fight.battle3DLosses(*f, 2.0, 1.0));
    CHECK_NEAR(fight.battle(*f)->minutemen, 18.0, 1e-9);
    CHECK_NEAR(fight.battle(*f)->enemy, enemy - 1.0, 1e-9);

    // Killed after the fight: the garrison of the sector we hold there, else the pool.
    LogisticsSim held(g, b, 44);
    held.threat().zones().push_back(raiderZone());
    held.threat().zones()[0].playerHeld = true;
    held.threat().zones()[0].garrison = 6.0;
    held.threat().rebuild();
    held.returnTroops(10.0);
    CHECK(held.menKilled(held.threat().zones()[0].center, 2.0) == 0);
    CHECK_NEAR(held.threat().zones()[0].garrison, 4.0, 1e-9);
    const Vec2 far{held.threat().zones()[0].center.x + 1.0e6, held.threat().zones()[0].center.y};
    CHECK(held.menKilled(far, 3.0) == -1);
    CHECK_NEAR(held.manpower(), 7.0, 1e-9);
}

TEST(flank_has_a_cost_and_is_learned_fast) {
    Balance bal;
    // Round 1: the main group alone hurts them less than a frontal line does.
    Battle front = fight(20, 0, 20, BattlePlan::Frontal);
    Battle flank = fight(20, 0, 20, BattlePlan::Flank);
    fightRound(front, bal);
    fightRound(flank, bal);
    CHECK(flank.enemy > front.enemy);
    // Read (familiarity > 0.5): weaker, and the flank group is caught on the way.
    bool backfire = false;
    CHECK_NEAR(planEffect(BattlePlan::Flank, 0.6, backfire), 0.7, 1e-12);
    CHECK(backfire);
    CHECK_NEAR(planEffect(BattlePlan::Flank, 0.4, backfire), 0.8, 1e-12);
    CHECK(!backfire);
    Battle read = fight(20, 0, 20, BattlePlan::Flank);
    Battle fresh = fight(20, 0, 20, BattlePlan::Flank);
    read.backfire = true;
    read.planFactor = 0.7;
    fightRound(read, bal);
    fightRound(fresh, bal);
    CHECK(read.minutemen < fresh.minutemen);

    // Learned 1.5x faster than other plans; no flank where there is no room.
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 61);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.returnTroops(60.0);
    using K = LogisticsSim::OrderKind;
    CHECK(sim.orderProblem(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Flank).empty());
    sim.learnSector(sim.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    CHECK(sim.sendOrder(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Flank));
    CHECK_NEAR(sim.planFamiliarity("raiders", BattlePlan::Flank),
               b.planMemoryPerUse * b.doctrine("raiders").learning * b.flankLearning, 1e-9);
    LogisticsSim tight(g, b, 62);
    InfluenceZone wreck = raiderZone();
    wreck.noFlank = true;
    tight.threat().zones().push_back(wreck);
    tight.threat().rebuild();
    tight.returnTroops(30.0);
    CHECK(!tight.orderProblem(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Flank).empty());
    CHECK(tight.orderProblem(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Frontal).empty());
}

TEST(sector_on_our_settlement_is_gone_while_we_own_it) {
    RoadGraph g;
    g.addNode({"manor", "Croup Manor", NodeKind::Settlement, {0, 0}, 0.0, "", "", "Fallout4.esm|0x0003C0FE"});
    g.addNode({"x", "X", NodeKind::Junction, {20000, 0}, 0.0, "", ""});
    g.addEdge("manor", "x", RoadKind::Street);
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 51);
    InfluenceZone z = raiderZone();
    z.id = "croup_manor";
    z.faction = "ghouls";
    z.center = {0, 0};
    z.location = "fallout4.esm|0x0003c0fe";
    sim.threat().zones().push_back(z);
    sim.threat().rebuild();
    sim.setOwnedSettlements({});
    CHECK(sim.threat().zones()[0].activity > 0.0);
    sim.setOwnedSettlements({"manor"});
    CHECK(sim.threat().zones()[0].activity == 0.0);
    sim.setOwnedSettlements({});
    CHECK(sim.threat().zones()[0].activity > 0.0);
}

TEST(marked_road_heading_turns_the_checkpoint_set) {
    // A heading marked in game wins over the straight line to the next node.
    const std::string roads = R"({"nodes": [
            {"id": "a", "pos": [0, 0], "heading": -30},
            {"id": "b", "pos": [1000, 0]}],
        "edges": [{"a": "a", "b": "b", "road": "highway"}]})";
    RoadGraph g;
    ConfigReport rep;
    CHECK(loadRoads(roads, g, rep) && rep.ok());
    Balance b;
    LogisticsSim sim(g, b, 1);
    CHECK_NEAR(sim.siteHeading(g.find("a")), 330.0, 1e-9);
    CHECK_NEAR(sim.siteHeading(g.find("b")), 270.0, 1e-9);  // unmarked: towards a, west
}

// ------------------------------------------------------------------ reports

TEST(reports_fit_the_terminal) {
    RoadGraph g = makeGraph();
    Balance b;
    b.riskAversion = 0.0;
    LogisticsSim sim(g, b, 11);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.dispatch(order("sanctuary", "depot", someCargo()));
    sim.advance(1.0);
    sim.lairCleared("lair");
    sim.lairRespawned("lair");
    InfluenceZone far = raiderZone();
    far.id = "a_rather_long_sector_identifier";
    far.center = {300000, 0};
    sim.threat().zones().push_back(far);
    sim.returnTroops(10.0);
    CHECK(sim.orderAssault(1, 10, 0, BattlePlan::FeignedRetreat).has_value());
    CHECK(battleReport(sim).find("Assault on a_rather_long") != std::string::npos);
    for (const std::string& text : {threatReport(sim, g), convoyReport(sim, g), statsReport(sim),
                                    chokepointReport(sim, g), warReport(sim), battleReport(sim)}) {
        CHECK(!text.empty());
        std::size_t start = 0;
        while (start < text.size()) {
            std::size_t end = text.find('\n', start);
            if (end == std::string::npos) end = text.size();
            CHECK(end - start <= kTerminalWidth);
            start = end + 1;
        }
    }
    CHECK(threatReport(sim, g).find("Raiders") != std::string::npos);
    CHECK(chokepointReport(sim, g).find("Old Bridge") == std::string::npos);  // not heard of yet
    sim.discoverGround(g.node(g.find("bridge")).pos);
    CHECK(chokepointReport(sim, g).find("[BRIDGE] Old Bridge") != std::string::npos);
    CHECK(chokepointReport(sim, g).find("None established.") != std::string::npos);
    // A checkpoint there: listed as held with its men, no longer one to hold.
    CHECK(sim.addCheckpoint("bridge", 1.0).has_value());
    const std::string cps = chokepointReport(sim, g);
    CHECK(cps.find("[HELD] Old Bridge") != std::string::npos);
    CHECK(cps.find("[BRIDGE] Old Bridge") == std::string::npos);
    // The threat report stays short enough for a message box.
    std::size_t rows = 0;
    for (char c : threatReport(sim, g, 2)) rows += c == '\n';
    CHECK(rows <= 2 * 2 + 5);
    CHECK(fit("abcdef", 4) == "abc.");
    CHECK(warReport(sim).find("OURS: Raider Camp") != std::string::npos);
    CHECK(warReport(sim).find("UNDER ATTACK in") != std::string::npos);
}

// Gunners Plaza is the Gunners' main base, left out
// when Sim Settlements 2 Chapter 2+ is installed (zones.json "skipWith").
TEST(sector_left_out_when_another_mod_owns_the_place) {
    std::vector<InfluenceZone> zones;
    ConfigReport rep;
    loadZones(R"({"zones": [
        {"id": "bridge_raiders", "faction": "raiders", "center": [40000, 0], "radius": 15000, "strength": 4},
        {"id": "plaza", "faction": "gunners", "center": [60000, 20000], "radius": 9000, "strength": 5,
         "name": "Gunners Plaza", "skipWith": "SS2_XPAC_Chapter2.esm"}]})",
              zones, rep);
    CHECK(rep.errors.empty() && zones.size() == 2 && zones[1].skipWith == "SS2_XPAC_Chapter2.esm");
    RoadGraph g = makeGraph();
    Balance b;
    LogisticsSim sim(g, b, 41);
    sim.threat().zones() = zones;
    sim.updateZoneActivity();
    sim.threat().rebuild();
    using K = LogisticsSim::OrderKind;
    sim.learnSector(0, KnowledgeLevel::Found, "Scouted");
    sim.learnSector(1, KnowledgeLevel::Found, "Scouted");
    const auto targets = [&] { return sim.orderTargets(K::Assault, {0, 0}); };
    const auto hasPlaza = [&](const std::vector<std::string>& t) {
        return std::find(t.begin(), t.end(), "plaza") != t.end();
    };

    // Without the mod: a Gunner sector like any other.
    CHECK(!sim.threat().zones()[1].skipped && sim.threat().zones()[1].activity > 0.0);
    CHECK(hasPlaza(targets()));
    const double before = sim.threat().samplePoint({60000, 20000}).value;
    CHECK(before > 0.0);

    // SS2 alone (Chapter 1): not that one. With it: gone from the map, orders, report.
    sim.setModPresent("SS2.esm", true);
    CHECK(!sim.threat().zones()[1].skipped);
    sim.setModPresent("SS2_XPAC_Chapter2.esm", true);
    CHECK(sim.threat().zones()[1].skipped && sim.threat().zones()[1].activity == 0.0);
    CHECK(!hasPlaza(targets()));
    CHECK(sim.threat().samplePoint({60000, 20000}).value < before);
    sim.returnTroops(30.0);
    CHECK(!sim.orderAssault(1, 10.0, 0.0, BattlePlan::Frontal));
    CHECK(sim.enemyFled("gunners", {60000, 20000}, 3) == -1);  // no Gunner sector left to regroup in
    CHECK(warReport(sim).find("Gunners Plaza") == std::string::npos);
    CHECK(warReport(sim).find("Raider Camp") != std::string::npos);

    // The mod removed: back on the next load.
    sim.setModPresent("SS2_XPAC_Chapter2.esm", false);
    CHECK(!sim.threat().zones()[1].skipped && hasPlaza(targets()));

    // Seen in game 2026-11-10: after loading a save the gate was gone (the loader
    // rebuilt the zones without skipWith).
    ByteWriter w;
    sim.save(w);
    LogisticsSim loaded(g, b, 42);
    loaded.threat().zones() = zones;
    ByteReader r(w.data());
    CHECK(loaded.load(r));
    CHECK(loaded.threat().zones()[1].skipWith == "SS2_XPAC_Chapter2.esm");
    loaded.setModPresent("SS2_XPAC_Chapter2.esm", true);
    CHECK(loaded.threat().zones()[1].skipped);
}

// Round reports tell what happened (system text).
TEST(battle_rounds_tell_what_happened) {
    CHECK(std::string(compassWord(0.0)) == "north" && std::string(compassWord(90.0)) == "east");
    CHECK(std::string(compassWord(-45.0)) == "north-west" && std::string(compassWord(200.0)) == "south");
    Battle before;
    before.kind = BattleKind::Assault;
    before.minutemen = 20.0;
    before.enemy = 10.0;
    before.enemyMorale = 60.0;
    for (int p = 0; p < static_cast<int>(kBattlePlanCount); ++p) {
        Battle after = before;
        after.round = 1;
        after.plan = static_cast<BattlePlan>(p);
        after.minutemen = 18.0;
        after.enemy = 7.0;
        const std::string note = battleNote(before, after, 90.0);
        CHECK(!note.empty() && note.size() <= 60);
        for (char c : note) CHECK(static_cast<unsigned char>(c) < 128);
    }
    Battle flank = before;
    flank.round = 1;
    flank.plan = BattlePlan::Flank;
    CHECK(battleNote(before, flank, 0.0).find("goes round") != std::string::npos);  // round 1: the main group alone
    Battle flankBefore = flank;
    Battle flank2 = flank;
    flank2.round = 2;
    CHECK(battleNote(flankBefore, flank2, 0.0).find("from the east") != std::string::npos);  // the side, not the front
    Battle front = flank;
    front.plan = BattlePlan::Frontal;
    CHECK(battleNote(before, front, 0.0).find("from the north") != std::string::npos);
    Battle read = flank;
    read.plan = BattlePlan::Ambush;
    read.backfire = true;
    CHECK(battleNote(before, read, 0.0).find("saw the ambush") != std::string::npos);
    Battle won = flank;
    won.round = 3;
    won.outcome = BattleOutcome::Won;
    won.enemyRouted = true;
    CHECK(battleNote(before, won, 0.0).find("break and run") != std::string::npos);
    Battle hurt = before;
    hurt.round = 4;
    before.round = 3;
    hurt.minutemen = 12.0;  // we lost 8, they lost 0
    CHECK(battleNote(before, hurt, -1.0) == "They are bleeding us.");

    // In the simulation: every round's report carries its note.
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 51);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary"});
    sim.returnTroops(30.0);
    CHECK(sim.orderAssault(0, 20.0, 0.0, BattlePlan::Flank));
    sim.advance(3.0);
    bool noted = false;
    for (const auto& e : sim.drainEvents())
        if (e.type == EventType::BattleReport && e.round == 1) noted = e.note.find("flank group") != std::string::npos;
    CHECK(noted);
}

// Reinforce a battle under way.
TEST(reinforce_a_battle_under_way) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 61);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.returnTroops(30.0);
    const auto id = sim.orderAssault(0, 10.0, 0.0, BattlePlan::Siege);
    CHECK(id.has_value());
    const double before = sim.battle(*id)->minutemen;
    const double morale = sim.battle(*id)->morale;
    CHECK_NEAR(sim.reinforceBattle(*id, 5.0), 5.0, 1e-9);
    CHECK_NEAR(sim.battle(*id)->minutemen, before + 5.0, 1e-9);
    CHECK_NEAR(sim.battle(*id)->morale, std::min(100.0, morale + b.reinforceMorale), 1e-9);
    CHECK_NEAR(sim.manpower(), 15.0, 1e-9);
    CHECK_NEAR(sim.reinforceBattle(*id, 50.0), 15.0, 1e-9);  // only what the pool has
    CHECK_NEAR(sim.reinforceBattle(*id, 5.0), 0.0, 1e-9);
    CHECK_NEAR(sim.reinforceBattle(999, 5.0), 0.0, 1e-9);
    sim.returnTroops(5.0);
    CHECK(sim.takeBattle3D(*id));
    const double in3D = sim.battle(*id)->minutemen;
    CHECK_NEAR(sim.reinforceBattle(*id, 5.0), 5.0, 1e-9);  // fought in 3D: they join there
    CHECK_NEAR(sim.battle(*id)->minutemen, in3D + 5.0, 1e-9);
    // In 3D the player is there: a new plan holds at once, a retreat is not delayed.
    CHECK(sim.orderPlan(*id, BattlePlan::Frontal));
    CHECK(sim.battle(*id)->plan == BattlePlan::Frontal);
    CHECK(sim.orderRetreat(*id));
    CHECK(sim.battle(*id)->retreatAt <= sim.now() + 1e-9);
}

// The army grows with our land; so does the enemy.
TEST(army_cap_by_settlements_and_the_enemy_grows_too) {
    RoadGraph g = makeGraph();
    Balance b;
    LogisticsSim sim(g, b, 71);
    CHECK_NEAR(sim.manpowerLimit(), b.manpowerCap, 1e-9);  // no settlements: the floor
    sim.setRecruitment(10, 0.0);
    CHECK_NEAR(sim.manpowerLimit(), 400.0, 1e-9);           // 10 x 40
    sim.returnTroops(1000.0);
    CHECK_NEAR(sim.manpower(), 400.0, 1e-9);
    CHECK_NEAR(sim.armySize(), 400.0, 1e-9);
    // 400 is 200 above the floor: x (1 + 0.5 x 200 / 200) = 1.5.
    CHECK_NEAR(sim.enemyScale(), 1.5, 1e-9);
    sim.setRecruitment(100, 0.0);
    sim.returnTroops(10000.0);
    CHECK_NEAR(sim.enemyScale(), b.enemyGrowthMax, 1e-9);  // capped
    LogisticsSim small(g, b, 72);
    small.returnTroops(50.0);
    CHECK_NEAR(small.enemyScale(), 1.0, 1e-9);
}

// The arsenal, salvage, enemy plans, ranks, spies,
// front commanders, provinces, the morning report, and all of it saved (v17/v18).
TEST(war_costs_ranks_spies_fronts_and_provinces) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    Doctrine& raiders = const_cast<Doctrine&>(b.doctrine("raiders"));
    raiders.salvageWeapons = 9.0;
    raiders.salvageSupplies = 30.0;
    raiders.captives = 3.0;
    raiders.planWeights = {0.0, 1.0, 0.0, 0.0, 0.0};  // always a flank attack
    b.firstNames = {"Walter"};
    b.lastNames = {"Brennan", "Delgado"};
    LogisticsSim sim(g, b, 81);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary"});
    sim.returnTroops(30.0);

    // The arsenal starts stocked; deliveries to the arsenal feed it.
    CHECK_NEAR(sim.weapons(), b.armoryStartWeapons, 1e-9);
    CHECK_NEAR(sim.armedShare(), 1.0, 1e-9);
    sim.addToArsenal(-55.0, 0.0);  // 5 kits for 30 men
    CHECK(sim.armedShare() < 0.2 && sim.armedPower() < 0.6);
    sim.addToArsenal(60.0, 0.0);

    // A roster appears with names from the lists.
    sim.advance(1.0);
    CHECK(sim.roster().size() >= static_cast<std::size_t>(b.rosterMin));
    CHECK(sim.roster()[0].name.rfind("Walter ", 0) == 0);

    // An assault: named men go with it; supplies are used; the sector pays salvage.
    const double suppliesBefore = sim.supplies();
    const auto id = sim.orderAssault(0, 25.0, 0.0, BattlePlan::Flank);
    CHECK(id.has_value());
    CHECK(sim.soldiersIn(*id).size() == 3);
    sim.addToArsenal(0.0, 0.0);
    const double weaponsBefore = sim.weapons();
    const double reserveBefore = sim.manpower();
    for (int h = 0; h < 30 && sim.battle(*id); ++h) sim.advance(1.0);
    CHECK(sim.threat().zones()[0].playerHeld);
    CHECK(sim.supplies() < suppliesBefore + sim.lastSalvage().supplies);  // the battle ate some
    CHECK(sim.lastSalvage().zone == 0 && sim.lastSalvage().weapons > 0.0 && sim.lastSalvage().recruits >= 1.0);
    CHECK(sim.weapons() > weaponsBefore - 25.0);  // losses cost kits, salvage paid some back
    CHECK(sim.manpower() >= reserveBefore);
    CHECK(sim.soldiersIn(*id).empty());  // back from the battle (or fallen)
    double xp = 0.0;
    for (const auto& s : sim.roster()) xp += s.xp;
    CHECK(xp > 0.0);

    // Promotion by xp.
    const auto vet = sim.enlist(Rank::Sergeant);
    CHECK(sim.soldier(vet)->rank == Rank::Sergeant && sim.soldier(vet)->xp >= b.rankXp[1]);

    // Spies: recon makes intel; the enemy's plan against our defense is then known.
    b.spyHome = "sanctuary";  // agents work from here (the Castle in the game)
    LogisticsSim war(g, b, 82);
    war.threat().zones().push_back(raiderZone());
    war.threat().rebuild();
    war.advance(1.0);
    CHECK(war.spyChance(SpyMission::Recon, war.roster()[0].id) > war.spyChance(SpyMission::FindLeader, war.roster()[0].id));
    CHECK(!war.spiesAvailable() && war.sendSpy(SpyMission::Recon, 0) == 0);  // not ours yet
    war.setOwnedSettlements({"sanctuary"});
    CHECK(war.spiesAvailable());
    CHECK(war.sendSpy(SpyMission::Disinform, 0) == 0);  // gone
    CHECK(war.sendSpy(SpyMission::Sabotage, 0) == 0);   // raiders keep no stores
    CHECK(war.sendSpy(SpyMission::Recon, 0) != 0);
    CHECK(war.sendSpy(SpyMission::Agitate, -1, "sanctuary") == 0);  // not occupied
    CHECK(war.spyJobs().size() == 1);
    // He walks there from the Castle first (here Sanctuary, 40000 away: about 7 h).
    CHECK(!war.agentArrived(war.spyJobs()[0]) && war.agentTravelHours(0) > 1.0);
    bool reported = false;
    for (int h = 0; h < 30 + static_cast<int>(war.agentTravelHours(0)) + 1; ++h) {
        war.advance(1.0);
        for (const auto& e : war.drainEvents()) reported |= e.type == EventType::SpyReport;
    }
    CHECK(reported && war.spyJobs().empty());

    // Enemy plans: announced with the attack, used in the battle (always a flank here).
    std::string warning;
    CHECK(war.rollEnemyPlan("raiders", 0, raiderZone().center, warning) == 1);
    CHECK(war.pendingEnemyPlan(0) % 128 == 1);
    CHECK(enemyPlanEdge(EnemyPlan::Flank, BattlePlan::Frontal, false) > enemyPlanEdge(EnemyPlan::Flank, BattlePlan::Encircle, false));
    CHECK(enemyPlanEdge(EnemyPlan::Infiltrate, BattlePlan::Frontal, true) < 1.0);

    // Provinces: a grid; ours grow around a sector we hold.
    CHECK(sim.provinceSide() == b.provinceSide);
    CHECK(sim.provinces().size() == static_cast<std::size_t>(b.provinceSide * b.provinceSide));
    sim.advance(48.0);
    CHECK(sim.provinceShareOurs() > 0.0);
    CHECK(sim.provinceAt(raiderZone().center) >= 0);
    CHECK(sim.provinceMax().x > sim.provinceMin().x && sim.provinceMax().y > sim.provinceMin().y);

    // A new grid is drawn at once (no creeping over an empty map); later changes creep.
    LogisticsSim fresh(g, b, 84);
    fresh.threat().zones().push_back(raiderZone());
    fresh.threat().rebuild();
    fresh.advance(0.1);
    int enemyCells = 0;
    for (const auto o : fresh.provinces()) enemyCells += o == 1 ? 1 : 0;
    CHECK(enemyCells > std::max(1, static_cast<int>(0.1 * b.provinceSide * 2.0)));
    CHECK(fresh.provinces()[static_cast<std::size_t>(fresh.provinceAt(raiderZone().center))] == 1);
    fresh.threat().zones()[0].playerHeld = true;
    fresh.advance(0.1);
    int oursNow = 0;
    for (const auto o : fresh.provinces()) oursNow += o == 0 ? 1 : 0;
    CHECK(oursNow > 0 && oursNow < enemyCells);

    // The map can ask for the grid before any step: it is drawn then.
    LogisticsSim early(g, b, 86);
    early.threat().zones().push_back(raiderZone());
    early.threat().rebuild();
    early.ensureProvinces();
    CHECK(early.provinces().size() == static_cast<std::size_t>(b.provinceSide * b.provinceSide));
    CHECK(early.provinces()[static_cast<std::size_t>(early.provinceAt(raiderZone().center))] == 1);

    // A small sector we hold inside a stronger enemy one is ours on the map.
    LogisticsSim inside(g, b, 85);
    InfluenceZone held = raiderZone();
    held.id = "held_bridge";
    held.radius = 5000;
    held.strength = 1.0;
    held.playerHeld = true;
    inside.threat().zones().push_back(raiderZone());
    inside.threat().zones().push_back(held);
    inside.threat().rebuild();
    inside.advance(0.1);
    CHECK(inside.provinces()[static_cast<std::size_t>(inside.provinceAt(held.center))] == 0);

    // Sites hold their ground for their own people past the sectors' reach (the map is
    // covered): a mirelurk pond stays the mirelurks' though raiders hold the sector next
    // door; the Brotherhood's place is theirs and no enemy of ours.
    LogisticsSim wide(g, b, 87);
    wide.threat().zones().push_back(raiderZone());
    wide.threat().rebuild();
    Site far;
    far.id = "far_site";
    far.pos = {40000, 19000};  // outside the raiders' 15000
    far.native = "mirelurks";
    wide.sites().push_back(far);
    wide.ensureProvinces();
    const int farCell = wide.provinceAt(far.pos);
    CHECK(farCell >= 0);
    CHECK(wide.provinceSites().size() == wide.provinces().size());
    CHECK(wide.provinceSites()[static_cast<std::size_t>(farCell)] == 0);
    const int farOwner = wide.provinces()[static_cast<std::size_t>(farCell)];
    CHECK(farOwner >= LogisticsSim::kNativeBase && wide.provinceOwnerName(farOwner) == "mirelurks");
    CHECK(LogisticsSim::friendlyNative("brotherhood") && !LogisticsSim::friendlyNative("raiders"));
    LogisticsSim bare(g, b, 87);  // the same without the site: nobody's
    bare.threat().zones().push_back(raiderZone());
    bare.threat().rebuild();
    bare.ensureProvinces();
    CHECK(bare.provinces()[static_cast<std::size_t>(bare.provinceAt(far.pos))] == -1);
    // The place of a sector goes with the sector (named alike), and is nobody's once the
    // sector is cleared; a place cleared in the game is nobody's whoever lives there.
    LogisticsSim placed(g, b, 88);
    InfluenceZone named = raiderZone();
    named.name = "Old Bridge Camp";
    placed.threat().zones().push_back(named);
    placed.threat().rebuild();
    Site camp;
    camp.id = "old_bridge_camp";
    camp.name = "Old Bridge Camp";
    camp.pos = {40000, 2000};
    camp.native = "gunners";  // the sector's holder wins over the head count
    Site cleared = far;
    cleared.id = "cleared_pond";
    cleared.clearedInGame = true;
    placed.sites().push_back(camp);
    placed.sites().push_back(cleared);
    placed.ensureProvinces();
    CHECK(placed.provinces()[static_cast<std::size_t>(placed.provinceAt(camp.pos))] == 1);
    CHECK(placed.provinces()[static_cast<std::size_t>(placed.provinceAt(far.pos))] == -1);

    // Front commander: a named soldier appointed (Sergeant or higher); in attack stance he
    // sends an army on his own. Nobody appointed: nothing happens.
    LogisticsSim front(g, b, 83);
    front.threat().zones().push_back(raiderZone());
    front.threat().rebuild();
    front.setOwnedSettlements({"sanctuary"});
    front.returnTroops(40.0);
    front.setFrontStance(FrontStance::Attack);
    front.advance(1.0);
    bool ordered = false;
    for (const auto& e : front.drainEvents()) ordered |= e.type == EventType::FrontOrder;
    CHECK(!ordered && front.activeFront() == FrontStance::Off);
    const auto pvt = front.enlist(Rank::Private);
    CHECK(!front.appoint(pvt, Duty::Front).empty());  // too junior
    const auto sgt = front.enlist(Rank::Sergeant);
    CHECK(front.appoint(sgt, Duty::Front).empty() && front.frontCommander() && front.frontCommander()->id == sgt);
    front.advance(1.0);
    for (const auto& e : front.drainEvents()) ordered |= e.type == EventType::FrontOrder;
    CHECK(ordered);

    // The morning report.
    const std::string report = dailyReport(sim);
    CHECK(report.find("MORNING REPORT") != std::string::npos);
    for (std::size_t start = 0; start < report.size();) {
        const auto end = report.find('\n', start);
        const auto line = report.substr(start, end == std::string::npos ? std::string::npos : end - start);
        CHECK(line.size() <= 40);
        if (end == std::string::npos) break;
        start = end + 1;
    }
    CHECK(rosterReport(sim).find("NAMED SOLDIERS") != std::string::npos);

    // Everything survives a save and load.
    ByteWriter w;
    sim.save(w);
    LogisticsSim back(g, b, 84);
    back.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK_NEAR(back.weapons(), sim.weapons(), 1e-9);
    CHECK_NEAR(back.supplies(), sim.supplies(), 1e-9);
    CHECK(back.roster().size() == sim.roster().size() && back.roster()[0].name == sim.roster()[0].name);
    CHECK(back.provinces() == sim.provinces());
}

// A sector of theirs relieves a battle we drag on (and
// is weaker meanwhile); organized enemies feint, then strike elsewhere, and learn
// whether we take the bait; a quartermaster runs supplies to the arsenal (v19).
TEST(relief_armies_feints_and_the_quartermaster) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    Doctrine& gunners = const_cast<Doctrine&>(b.doctrine("gunners"));
    gunners.relief = 100.0;        // help comes as soon as it may
    gunners.feint = 0.9;
    b.reliefAfterRounds = 1;
    b.reliefSpeed = 1e9;           // arrives within the hour
    b.artilleryNode = "depot";

    // Relief: our siege of g1 drags on; g2 sends a third of its men.
    LogisticsSim sim(g, b, 91);
    sim.threat().zones().push_back(gunnerZone("g1", {40000, 0}));
    sim.threat().zones().push_back(gunnerZone("g2", {60000, 20000}));
    sim.threat().rebuild();
    sim.returnTroops(60.0);
    const auto id = sim.orderAssault(0, 40.0, 0.0, BattlePlan::Siege);
    CHECK(id.has_value());
    const double enemyAtStart = sim.battle(*id)->startEnemy;
    sim.advance(0.25);  // pressured siege: relief leaves right away
    CHECK(sim.reliefOnWay(*id) >= 1.0);
    CHECK_NEAR(sim.reliefAway(1), b.reliefShare, 1e-9);
    CHECK_NEAR(sim.reliefAway(0), 0.0, 1e-9);
    {   // saved on its way
        ByteWriter w;
        sim.save(w);
        LogisticsSim back(g, b, 92);
        back.threat().zones().push_back(gunnerZone("g1", {40000, 0}));
        back.threat().zones().push_back(gunnerZone("g2", {60000, 20000}));
        ByteReader r(w.data());
        CHECK(back.load(r) && r.atEnd());
        CHECK_NEAR(back.reliefAway(1), sim.reliefAway(1), 1e-9);
        CHECK_NEAR(back.reliefOnWay(*id), sim.reliefOnWay(*id), 1e-9);
    }
    bool arrived = false;
    sim.advance(1.0);
    for (const auto& e : sim.drainEvents()) arrived |= e.type == EventType::EnemyRelief && e.flag && e.battle == *id;
    CHECK(arrived);
    CHECK(!sim.battle(*id) || sim.battle(*id)->startEnemy > enemyAtStart);
    for (int h = 0; h < 60 && sim.battle(*id); ++h) sim.advance(1.0);
    CHECK_NEAR(sim.reliefAway(1), 0.0, 1e-9);  // the battle is over: they went home

    // Feints: an attack on the depot is a feint; the real one hits a sector we hold.
    b.unseenWarningHours = 1e6;  // the word at once (who sees it has its own test)
    bool feinted = false;
    for (std::uint32_t seed = 1; seed < 40 && !feinted; ++seed) {
        LogisticsSim war(g, b, seed);
        InfluenceZone held1 = gunnerZone("g1", {40000, 0});
        held1.playerHeld = true;
        held1.garrison = 10.0;
        InfluenceZone held2 = gunnerZone("g2", {60000, 20000});
        held2.playerHeld = true;
        held2.garrison = 10.0;
        war.threat().zones().push_back(held1);
        war.threat().zones().push_back(held2);
        war.threat().zones().push_back(gunnerZone("g3", {80000, 20000}));
        war.threat().rebuild();
        war.setOwnedSettlements({"sanctuary", "depot"});
        const int depotKey = 100000 + static_cast<int>(g.find("depot"));
        CHECK(war.attackSettlement("depot"));
        if (war.feintAt(depotKey) == 0) continue;
        feinted = true;
        war.drainEvents();
        CHECK(war.playerDefendsSettlement("depot", true));  // the General hurries there
        bool revealed = false, struck = false;
        double warning = 0.0;
        for (int h = 0; h < 5; ++h) {
            war.advance(1.0);
            for (const auto& e : war.drainEvents()) {
                revealed |= e.type == EventType::FeintRevealed;
                if (e.type == EventType::ZoneAttacked) {
                    struck = true;
                    warning = e.holdHours;
                }
            }
        }
        CHECK(revealed && struck);
        CHECK(warning <= b.zoneHoldHours * b.feintWarning + 1e-6);  // less time to answer
        CHECK(war.threat().zones()[0].underAttack || war.threat().zones()[1].underAttack);
        CHECK(war.feintBait("gunners") > 0.5);  // he took the bait: they feint more
        // A feint attack is weaker than a real one.
        CHECK(war.settlementAttackers("depot") > 0.0);
    }
    CHECK(feinted);
    CHECK(LogisticsSim(g, b, 1).feintBait("raiders") == 0.5);

    // Quartermaster: a run when due, from the settlement with the safest road.
    LogisticsSim qm(g, b, 93);
    qm.setOwnedSettlements({"sanctuary", "depot"});
    CHECK(qm.nextSupplyRuns().empty());  // off on a new install
    qm.setQuartermaster(true);
    auto runs = qm.nextSupplyRuns();
    CHECK(runs.size() == 1 && runs[0] == "sanctuary");
    CHECK(qm.nextSupplyRuns().empty());  // not again until the interval passes
    qm.advance(b.supplyRunHours * 0.5);
    CHECK(qm.nextSupplyRuns().empty());
    qm.addToArsenal(0.0, -1e6);           // the arsenal runs dry: the next run comes early
    CHECK(qm.nextSupplyRuns().size() == 1);
    qm.addToArsenal(0.0, 1000.0);
    qm.advance(b.supplyRunHours * 0.5);
    CHECK(qm.nextSupplyRuns().empty());
    qm.advance(b.supplyRunHours * 0.6);
    CHECK(qm.nextSupplyRuns().size() == 1);
    ByteWriter w;
    qm.save(w);
    LogisticsSim back(g, b, 94);
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.quartermaster() && back.nextSupplyRunAt() == qm.nextSupplyRunAt());

    // Due, but no settlement can reach the arsenal: still due, routes tried again only
    // after a game hour (not on every tick).
    LogisticsSim cut(g, b, 95);
    cut.setQuartermaster(true);
    cut.setOwnedSettlements({"depot"});  // only the arsenal itself
    CHECK(cut.nextSupplyRuns().empty());
    CHECK(cut.supplyRetryAt() > cut.now());
    cut.setOwnedSettlements({"sanctuary", "depot"});
    CHECK(cut.nextSupplyRuns().empty());  // waits for the retry hour
    cut.advance(1.1);
    auto late = cut.nextSupplyRuns();
    CHECK(late.size() == 1 && late[0] == "sanctuary");
}

// Seen in game 2026-11-11: deathclaws occupied Abernathy Farm. Creatures never attack
// or occupy a settlement, and do not hide the army next to them.
TEST(creatures_never_take_settlements) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    Doctrine claws;
    claws.faction = "deathclaws";
    claws.infestation = 1.0;
    claws.attackPerDay = 0.0;
    b.doctrines.push_back(claws);
    InfluenceZone nest;
    nest.id = "claws";
    nest.faction = "deathclaws";
    nest.center = {3000, 0};
    nest.radius = 9000;
    nest.strength = 5.0;
    {   // only creatures near: no attack at all
        LogisticsSim sim(g, b, 101);
        sim.threat().zones().push_back(nest);
        sim.threat().rebuild();
        sim.setOwnedSettlements({"sanctuary"});
        CHECK(!sim.attackSettlement("sanctuary"));
    }
    {   // creatures and a weaker raider gang: the raiders attack
        LogisticsSim sim(g, b, 102);
        sim.threat().zones().push_back(nest);
        InfluenceZone gang = raiderZone();
        gang.center = {9000, 0};
        gang.strength = 2.0;
        sim.threat().zones().push_back(gang);
        sim.threat().rebuild();
        sim.setOwnedSettlements({"sanctuary"});
        CHECK(sim.attackSettlement("sanctuary"));
        CHECK(sim.settlement("sanctuary")->attacker == "raiders");
    }
}

// Any post size may be chosen; posts anywhere on a road,
// for the enemy too; added road nodes survive a save and go on a fresh load.
TEST(chosen_tier_and_posts_anywhere_on_a_road) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 111);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary", "depot"});
    sim.returnTroops(40.0);
    // A chosen tier overrides the recommended one.
    DispatchOrder o = order("sanctuary", "bridge", someCargo());
    const auto built = sim.dispatchBuild(o, "bridge", false, 0);
    CHECK(static_cast<bool>(built));
    CHECK(sim.caravan(built.id)->buildTier == 0);
    CHECK(sim.siteTier("bridge") > 0);  // the danger there recommends more

    // A post on the road between Sanctuary and Junction A.
    const std::size_t nodes = g.nodeCount(), edges = g.edgeCount();
    const std::string id = sim.roadsideSite({10000, 400});
    CHECK(id == "road_1");
    CHECK(g.nodeCount() == nodes + 1 && g.edgeCount() == edges + 2);
    CHECK(g.node(g.find(id)).roadside && std::abs(g.node(g.find(id)).pos.y - 400.0) < 1.0);  // where asked
    CHECK(sim.roadsideSite({10100, 300}) == id);     // the same place: the same node
    CHECK(sim.roadsideSite({10000, 9000}).empty());  // no road there
    CHECK(sim.addCheckpoint(id).has_value());
    ByteWriter w;
    sim.save(w);
    RoadGraph g2 = makeGraph();
    LogisticsSim back(g2, b, 112);
    back.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(g2.find(id) != kInvalidNode && g2.nodeCount() == nodes + 1);
    CHECK(back.postAt(id) != nullptr);
    // Loading a save without it drops the added node again.
    RoadGraph g0 = makeGraph();
    ByteWriter empty;
    LogisticsSim(g0, b, 114).save(empty);
    RoadGraph g3 = makeGraph();
    LogisticsSim other(g3, b, 115);
    CHECK(other.roadsideSite({10000, 400}) == "road_1" && g3.nodeCount() == nodes + 1);
    ByteReader rp(empty.data());
    CHECK(other.load(rp));
    CHECK(g3.nodeCount() == nodes);  // trimmed back to roads.json

    // The enemy puts a post on a road too.
    Balance eb = b;
    eb.enemyRoadside = 1.0;
    eb.enemyPostPerDay = 50.0;
    for (auto& d : eb.doctrines)
        if (d.faction == "raiders") d.postsCalm = 2.0;
    RoadGraph g4 = makeGraph();
    LogisticsSim war(g4, eb, 117);
    war.threat().zones().push_back(raiderZone());
    war.threat().rebuild();
    war.advance(24.0);
    bool roadside = false;
    for (const auto& p : war.threat().enemyPosts()) roadside |= g4.node(p.node).roadside;
    CHECK(roadside);
}

// Every place has a role; held ground develops it
// (dynamic, with upkeep); their sites strengthen them; ours draw them; lost ground
// loses the site.
TEST(sites_develop_with_the_ground_they_stand_on) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    b.siteGrowthPerDay = 2.0;
    b.siteEnemyGrowth = 2.0;
    LogisticsSim sim(g, b, 121);
    InfluenceZone ours = raiderZone();
    ours.playerHeld = true;
    ours.modifier = 0.0;  // quiet: safe to build
    sim.threat().zones().push_back(ours);
    InfluenceZone gun = gunnerZone("g", {72000, 15000});
    sim.threat().zones().push_back(gun);
    sim.threat().rebuild();
    Site town;
    town.id = "camp";
    town.name = "Raider Camp";
    town.pos = {40000, -5000};
    town.role = SiteRole::Town;
    Site watch = town;
    watch.id = "tower";
    watch.pos = {42000, 3000};
    watch.role = SiteRole::Watch;
    Site theirs = town;
    theirs.id = "plant";
    theirs.name = "Plant";
    theirs.pos = {72000, 15000};
    theirs.role = SiteRole::Factory;
    Site skip = town;
    skip.id = "ss2";
    skip.skipWith = "SS2.esm";
    sim.sites() = {town, watch, theirs, skip};
    sim.setModPresent("SS2.esm", true);
    sim.returnTroops(20.0);
    sim.addToArsenal(0.0, 500.0);
    bool grew = false;
    for (int h = 0; h < 72; ++h) {
        sim.advance(1.0);
        for (const auto& e : sim.drainEvents()) grew |= e.type == EventType::SiteGrew && e.flag;
    }
    CHECK(grew);
    CHECK(sim.site("camp")->owner == "us" && sim.site("camp")->stage >= 1.0);
    CHECK(sim.site("plant")->owner == "gunners" && sim.site("plant")->stage >= 1.0);
    CHECK(sim.site("ss2")->skipped && sim.site("ss2")->stage == 0.0);
    CHECK(sim.siteStaff() >= 2.0);                   // a soldier per stage
    CHECK(sim.factionSiteBonus("gunners") > 1.0);    // their factory makes them stronger
    CHECK(sim.factionSiteBonus("raiders") == 1.0);
    CHECK(sim.intelOn(1) == false);                  // the lookout reaches 20000, the Gunners are far
    CHECK(sim.intelOn(0));                           // but sees our own sector's ground
    CHECK(sim.sitesNear({40000, -5000}, 100.0).size() == 1);
    // Saved by id.
    ByteWriter w;
    sim.save(w);
    RoadGraph g2 = makeGraph();
    LogisticsSim back(g2, b, 122);
    back.threat().zones() = sim.threat().zones();
    back.sites() = {town, watch, theirs, skip};
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.site("camp")->owner == "us" && std::abs(back.site("camp")->stage - sim.site("camp")->stage) < 1e-9);
    // Without supplies a site runs down.
    sim.addToArsenal(0.0, -1e9);
    const double stage = sim.site("camp")->stage;
    sim.advance(48.0);
    CHECK(sim.site("camp")->stage < stage);
}

// Enemies who give up become captives who work at the sector we
// took; raids and feints are for armies, not creatures.
TEST(captives_work_and_raids_are_for_armies) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    Doctrine claws;
    claws.faction = "ghouls";
    claws.infestation = 1.0;
    b.doctrines.push_back(claws);
    b.siteGrowthPerDay = 0.5;
    LogisticsSim sim(g, b, 131);
    InfluenceZone ours = raiderZone();
    ours.playerHeld = true;
    ours.modifier = 0.0;
    sim.threat().zones().push_back(ours);
    InfluenceZone nest = raiderZone();
    nest.id = "nest";
    nest.faction = "ghouls";
    nest.center = {80000, 15000};
    sim.threat().zones().push_back(nest);
    sim.threat().rebuild();
    sim.learnSector(1, KnowledgeLevel::Found, "Scouted");
    CHECK(sim.orderTargets(LogisticsSim::OrderKind::Raid, {0, 0}).empty());
    CHECK(sim.orderTargets(LogisticsSim::OrderKind::Assault, {0, 0}).size() == 1);
    CHECK(sim.addCaptives({40000, 0}, 4.0) == 0);
    CHECK(sim.addCaptives({-90000, 0}, 4.0) == -1);  // no held sector near
    CHECK_NEAR(sim.captivesIn(0), 4.0, 1e-9);
    sim.advance(24.0);
    CHECK(sim.captivesIn(0) < 4.0 && sim.captivesIn(0) > 3.0);  // some slip away
    ByteWriter w;
    sim.save(w);
    RoadGraph g2 = makeGraph();
    LogisticsSim back(g2, b, 132);
    back.threat().zones() = sim.threat().zones();
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK_NEAR(back.captivesIn(0), sim.captivesIn(0), 1e-9);
    // The sector falls: they are free.
    sim.threat().zones()[0].playerHeld = false;
    sim.advance(1.0);
    CHECK(sim.captivesIn(0) == 0.0);

    // Taken in the fight a moment before the sector is ours (Easy City Downs, 2026-11-21):
    // they go to the sector the assault is taking, and work there once it is won.
    LogisticsSim raid(g, b, 133);
    raid.threat().zones() = {raiderZone()};
    raid.threat().rebuild();
    raid.returnTroops(60.0);
    raid.learnSector(raid.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto id = raid.sendOrder(LogisticsSim::OrderKind::Assault, "bridge_raiders", 60.0, 0.0, BattlePlan::Frontal);
    CHECK(id.has_value() && raid.takeBattle3D(*id));
    const Vec2 at = raid.threat().zones()[0].center;
    CHECK(raid.addCaptives(at, 2.0) == 0);
    raid.advance(0.5);  // still being taken: they wait
    CHECK_NEAR(raid.captivesIn(0), 2.0, 1e-9);
    CHECK(id && raid.resolveBattle3D(*id, 0.0, 1000.0, 1));
    raid.advance(0.5);
    CHECK(raid.threat().zones()[0].playerHeld);
    CHECK(raid.captivesIn(0) > 1.5);
}

// Captives keep who they were, whatever sector they are held in: raiders who gave up near
// a sector taken from super mutants work there as raiders, and super mutants are never
// brought in (they fight to the death); the Institute's scientists can be. An older save's
// captives of such a sector are let go.
TEST(captives_remember_who_they_were) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 141);
    InfluenceZone hall = raiderZone();
    hall.faction = "supermutants";
    hall.playerHeld = true;
    hall.modifier = 0.0;
    sim.threat().zones().push_back(hall);
    sim.threat().rebuild();
    CHECK(!sim.canBeCaptive("supermutants") && !sim.canBeCaptive("ghouls") && !sim.canBeCaptive("machines"));
    CHECK(sim.canBeCaptive("raiders") && sim.canBeCaptive("triggermen"));
    CHECK(sim.canBeCaptive("institute"));                                // its scientists
    CHECK(!sim.takesCaptivesFrom("institute", BattlePlan::Encircle));  // its armies are synths
    CHECK(sim.addCaptives({40000, 0}, 2.0, "supermutants") == -1);
    CHECK(sim.captivesIn(0) == 0.0 && sim.captiveFactionIn(0).empty());
    CHECK(sim.addCaptives({40000, 0}, 2.0, "raiders") == 0);
    CHECK(sim.addCaptives({40000, 0}, 1.0, "triggermen") == 0);
    CHECK_NEAR(sim.captivesIn(0), 3.0, 1e-9);
    CHECK(sim.captiveFactionIn(0) == "raiders");
    ByteWriter w;
    sim.save(w);
    RoadGraph g2 = makeGraph();
    LogisticsSim back(g2, b, 142);
    back.threat().zones() = sim.threat().zones();
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.captiveFactionIn(0) == "raiders");
    CHECK_NEAR(back.captivesIn(0), 3.0, 1e-9);

    // a group with no faction (saved before v44) in the super mutants' old sector: let go
    LogisticsSim old(g, b, 143);
    old.threat().zones().push_back(hall);
    old.threat().rebuild();
    CHECK(old.addCaptives({40000, 0}, 2.0) == 0);
    CHECK(old.captiveFactionIn(0).empty());
    old.advance(1.0);
    CHECK(old.captivesIn(0) == 0.0);
}

// Influence spreads along the roads; a sector whose every road to its own crosses our
// ground is cut off (no help, starves, gives up); empty places go to whoever has
// influence there.
TEST(influence_encirclement_and_empty_places_taken) {
    auto build = [] {
        RoadGraph g;
        g.addNode({"b", "West Camp", NodeKind::Junction, {0, 0}, 0.0, "", ""});
        g.addNode({"m", "Middle", NodeKind::Junction, {20000, 0}, 0.0, "", ""});
        g.addNode({"a", "East Camp", NodeKind::Junction, {40000, 0}, 0.0, "", ""});
        g.addNode({"far", "Far", NodeKind::Junction, {60000, 0}, 0.0, "", ""});
        g.addNode({"home", "Home", NodeKind::Settlement, {20000, 20000}, 0.0, "", ""});
        g.addEdge("b", "m", RoadKind::Street);
        g.addEdge("m", "a", RoadKind::Street);
        g.addEdge("a", "far", RoadKind::Street);
        g.addEdge("m", "home", RoadKind::Street);
        return g;
    };
    auto zone = [](const std::string& id, Vec2 c) {
        InfluenceZone z = raiderZone();
        z.id = id;
        z.center = c;
        z.radius = 5000;
        z.strength = 3.0;
        return z;
    };
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    b.encircleSurrenderPerDay = 1e9;  // gives up as soon as it may
    b.encircleSurrenderDays = 4.0;
    b.encircleBreakoutPerDay = 0.0;
    RoadGraph g = build();
    LogisticsSim sim(g, b, 141);
    InfluenceZone mid = zone("mid", {20000, 0});
    mid.playerHeld = true;
    mid.modifier = 0.0;
    sim.threat().zones() = {zone("west", {0, 0}), mid, zone("east", {40000, 0})};
    sim.threat().rebuild();
    sim.setOwnedSettlements({"home"});
    Site ruin;
    ruin.id = "ruin";
    ruin.name = "Old Ruin";
    ruin.pos = {20000, 16000};  // 4000 from home: not ours by being next to it
    ruin.clearedInGame = true;
    Site den = ruin;  // raiders who stay home: their ground is only round the place
    den.id = "den";
    den.name = "Den";
    den.pos = {55000, 15000};
    den.clearedInGame = false;
    den.native = "raiders";
    sim.sites() = {ruin, den};
    sim.ensureProvinces();
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({55000, 15000}))] == LogisticsSim::kNativeBase);
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({55000, 9000}))] != LogisticsSim::kNativeBase);
    // Influence: ours round home; none from raiders (they stay at their camps) nor the den.
    const auto& inf = sim.influence();
    CHECK(inf[static_cast<std::size_t>(sim.provinceAt({20000, 19000}))] == 0);
    CHECK(inf[static_cast<std::size_t>(sim.provinceAt({500, 6000}))] != 1);  // west's camp: no wash round it
    CHECK(inf[static_cast<std::size_t>(sim.provinceAt({55000, 15000}))] != LogisticsSim::kNativeBase);
    CHECK(sim.roadState(g.edgesAt(g.find("home"))[0]) == 0);              // our road home is safe
    CHECK(sim.ourRoadCells()[static_cast<std::size_t>(sim.provinceAt({20000, 10000}))] == 1);  // and ours on the map
    // Both camps are cut from each other by our sector in the middle; ours is not.
    std::vector<SimEvent> events;
    sim.advance(2.0);
    for (auto& e : sim.drainEvents()) events.push_back(e);
    CHECK(sim.encircledDays(0) > 0.0 && sim.encircledDays(2) > 0.0);
    CHECK(sim.encircledDays(1) == 0.0);
    CHECK(std::any_of(events.begin(), events.end(), [](const SimEvent& e) {
        return e.type == EventType::Encirclement && !e.flag && e.note.find("cut off") != std::string::npos;
    }));
    sim.advance(46.0);
    CHECK(sim.threat().zones()[2].modifier < 0.95 && sim.threat().zones()[2].modifier > 0.85);  // 5% a day
    // The empty place has been nobody's for 2 days: still nobody's.
    CHECK(sim.siteTakenBy(0).empty());
    // Influence alone claims ground without holding it (NCR rule: no passive SiteTaken flip).
    sim.advance(26.0);
    bool taken = false;
    for (auto& e : sim.drainEvents()) taken |= e.type == EventType::SiteTaken && e.flag;
    CHECK(!taken && sim.siteTakenBy(0).empty());
    // Physically holding the place (via a manned roadside post) holds the site.
    const std::string rs = sim.roadsideSite({20000, 16000});
    CHECK(!rs.empty());
    CHECK(sim.addCheckpoint(rs, 1.0, 2.0).has_value());
    CHECK(sim.siteTakenBy(0) == "minutemen");
    // Saved by id.
    ByteWriter w;
    sim.save(w);
    RoadGraph g2 = build();
    LogisticsSim back(g2, b, 142);
    back.threat().zones() = sim.threat().zones();
    back.sites() = {ruin, den};
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.siteTakenBy(0) == "minutemen");
    CHECK(std::abs(back.encircledDays(2) - sim.encircledDays(2)) < 1e-6);
    // Past the surrender days raiders do not give up: the camps scatter (left empty).
    sim.advance(26.0);
    CHECK(sim.threat().zones()[2].vacant && sim.threat().zones()[0].vacant);
    CHECK(!sim.threat().zones()[2].playerHeld);
    // Creatures cut off do not starve.
    Balance bc = b;
    Doctrine nest;
    nest.faction = "ghouls";
    nest.infestation = 1.0;
    bc.doctrines.push_back(nest);
    RoadGraph g3 = build();
    LogisticsSim cr(g3, bc, 143);
    InfluenceZone w1 = zone("west", {0, 0}), e1 = zone("east", {40000, 0});
    w1.faction = e1.faction = "ghouls";
    cr.threat().zones() = {w1, mid, e1};
    cr.threat().rebuild();
    cr.setOwnedSettlements({"home"});
    cr.advance(100.0);
    CHECK(cr.encircledDays(2) > 3.0 && cr.threat().zones()[2].modifier >= 1.0 && !cr.threat().zones()[2].playerHeld);
}

// The front moves during an assault (the share of them beaten = the share of their
// ground, from our side); a settlement of ours is ours by its Location even when its
// map marker stands far from the workbench (Jamaica Plain).
TEST(front_moves_during_an_assault_and_our_settlement_by_location) {
    RoadGraph g;
    g.addNode({"home", "Home", NodeKind::Settlement, {0, 10000}, 0.0, "", "", "Fallout4.esm|0x50C08"});
    g.addNode({"j", "J", NodeKind::Junction, {20000, 10000}, 0.0, "", ""});
    g.addNode({"a", "A", NodeKind::Junction, {40000, 10000}, 0.0, "", ""});
    g.addNode({"n", "N", NodeKind::Junction, {60000, 0}, 0.0, "", ""});
    g.addNode({"s", "S", NodeKind::Junction, {60000, 20000}, 0.0, "", ""});
    g.addEdge("home", "j", RoadKind::Street);
    g.addEdge("j", "a", RoadKind::Street);
    g.addEdge("a", "n", RoadKind::Street);
    g.addEdge("a", "s", RoadKind::Street);
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 161);
    InfluenceZone z = raiderZone();
    z.center = {40000, 10000};
    z.radius = 10000;
    sim.threat().zones() = {z};
    sim.threat().rebuild();
    sim.setOwnedSettlements({"home"});
    Site plain;
    plain.id = "plain";
    plain.name = "Plain";
    plain.pos = {1300, 12800};  // 3082 from the workbench
    plain.location = "Fallout4.esm|0x50C08";
    plain.native = "ghouls";
    sim.sites() = {plain};
    sim.ensureProvinces();
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({1300, 12800}))] == 0);
    sim.returnTroops(30.0);
    const auto id = sim.orderAssault(0, 20.0, 0.0, BattlePlan::Frontal);
    CHECK(id.has_value());
    CHECK(sim.takeBattle3D(*id));
    const double enemy = sim.battle(*id)->enemy;
    CHECK(sim.battle3DLosses(*id, 0.0, enemy * 0.6));
    sim.advance(0.5);  // at once, not creeping
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({35500, 10000}))] == 0);  // our side of it
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({44500, 10000}))] == 1);  // still theirs
    // raiders hold only round their camp, however far their sector reaches
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({48000, 10000}))] != 1);
    // A camp another mod gives us (You and What Army 2): ours only while it is on.
    Foothold camp;
    camp.id = "yawa2_1";
    camp.pos = {60000, 19000};
    sim.footholds() = {camp};
    sim.markProvincesStale();
    sim.ensureProvinces();
    const auto at = static_cast<std::size_t>(sim.provinceAt({60000, 19000}));
    CHECK(sim.provinces()[at] != 0);
    sim.footholds()[0].active = true;
    sim.markProvincesStale();
    sim.ensureProvinces();
    CHECK(sim.provinces()[at] == 0);
    sim.advance(1.0);  // influence again (once an hour)
    CHECK(sim.influence()[at] == 0);
    std::vector<Foothold> read;
    ConfigReport rep;
    CHECK(loadFootholds(R"({"footholds": [{"id": "c", "name": "Camp", "pos": [1, 2], "plugin": "YouAndWhatArmy2.esm", "enable": "0x0008A1"}]})",
                        read, rep));
    CHECK(read.size() == 1 && read[0].enable == 0x8A1 && !read[0].active);
    // A road as it runs on the map (either way round), else the straight line.
    std::vector<RoadPath> paths;
    CHECK(loadRoadPaths(R"({"paths": [{"a": "j", "b": "home", "points": [[20000, 10000], [10000, 14000], [0, 10000]]}]})", paths, rep));
    sim.setRoadPaths(paths);
    const EdgeIndex homeRoad = g.edgesAt(g.find("home"))[0];  // home - j
    const auto way = sim.edgePath(homeRoad);
    CHECK(way.size() == 3 && way.front().x == 0.0 && way[1].y == 14000.0);
    const auto straightWay = sim.edgePath(g.edgesAt(g.find("n"))[0]);
    CHECK(straightWay.size() == 2);
}

// A manned post of ours holds the ground round it; a place's people hold as far as
// they stand (its reach); a sector whose own place the game cleared is empty.
TEST(post_ground_place_reach_and_cleared_place_empties_its_sector) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 171);
    InfluenceZone z = raiderZone();  // at the bridge (40000, 0), its lair's Location
    z.location = "Fallout4.esm|0x99";
    sim.threat().zones() = {z};
    sim.threat().rebuild();
    Site camp;
    camp.id = "camp";
    camp.name = "Raider Camp";
    camp.pos = {40000, 0};
    camp.location = "Fallout4.esm|0x99";
    Site far;
    far.id = "far";
    far.name = "Far Shack";
    far.pos = {60000, 20000};
    far.native = "raiders";
    far.people = {{60000, 14500}, {60500, 14000}};  // where they stand outdoors
    sim.sites() = {camp, far};
    CHECK(sim.addCheckpoint("a", 1.0, 2.0).has_value());  // our post at (20000, 0)
    sim.ensureProvinces();
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({21500, 0}))] == 0);
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({60000, 14500}))] == LogisticsSim::kNativeBase);  // 5500 out
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({63500, 20000}))] != LogisticsSim::kNativeBase);  // none stand there
    // a big gang also holds the land round its ground nobody else holds
    sim.sites()[1].folkOut = 30;  // 900 x sqrt(30): ~4900 more
    sim.markProvincesStale();
    sim.ensureProvinces();
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({63500, 20000}))] == LogisticsSim::kNativeBase);
    sim.sites()[1].folkOut = 0;
    // stray creatures (no place of their kind near) hold where they stand
    Site nest;
    nest.id = "nest";
    nest.name = "Mirelurk Nest";
    nest.pos = {50000, 20000};
    nest.native = "mirelurks";
    sim.sites().push_back(nest);
    sim.wild() = {{{50000, 12000}, "mirelurks"}};
    sim.markProvincesStale();
    sim.ensureProvinces();
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({50000, 12000}))] == LogisticsSim::kNativeBase + 1);
    sim.sites().pop_back();
    sim.wild().clear();
    sim.markProvincesStale();
    sim.ensureProvinces();
    // the camp's raiders all stay inside: it holds its grounds only, however big its sector
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({40000, 1000}))] == 1);
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({40000, 4000}))] != 1);
    sim.sites()[0].clearedInGame = true;
    sim.advance(2.0);
    CHECK(sim.threat().zones()[0].vacant);
    // a cleared place is nobody's round itself only: the people of another place who
    // stand nearer to it still hold where they stand
    sim.sites()[1].people.push_back({44500, 0});
    sim.markProvincesStale();
    sim.ensureProvinces();
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({40000, 0}))] < 0);
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({44500, 0}))] == LogisticsSim::kNativeBase);
}

// One super mutant is worth several Minutemen: the same order against them is a far
// worse bet than against raiders; a place whose marker is off holds no ground.
TEST(fighters_count_by_strength_and_gone_places_hold_nothing) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim raiders(g, b, 181);
    raiders.threat().zones() = {raiderZone()};
    raiders.threat().rebuild();
    raiders.returnTroops(15.0);
    RoadGraph g2 = makeGraph();
    LogisticsSim mutants(g2, b, 182);
    InfluenceZone m = raiderZone();
    m.faction = "supermutants";
    mutants.threat().zones() = {m};
    mutants.threat().rebuild();
    mutants.returnTroops(15.0);
    const double vsRaiders = raiders.forecastOrder(LogisticsSim::OrderKind::Assault, "bridge_raiders", 15.0, 0.0, BattlePlan::Frontal);
    const double vsMutants = mutants.forecastOrder(LogisticsSim::OrderKind::Assault, "bridge_raiders", 15.0, 0.0, BattlePlan::Frontal);
    CHECK(vsMutants < vsRaiders);
    CHECK(vsMutants < 0.6);
    // gone
    Site ship;
    ship.id = "ship";
    ship.name = "Ship";
    ship.pos = {60000, 20000};
    ship.native = "ironsides";
    raiders.sites() = {ship};
    raiders.ensureProvinces();
    const auto at = static_cast<std::size_t>(raiders.provinceAt({60000, 20000}));
    CHECK(raiders.provinces()[at] == LogisticsSim::kNativeBase);
    raiders.sites()[0].gone = true;
    raiders.markProvincesStale();
    raiders.ensureProvinces();
    CHECK(raiders.provinces()[at] != LogisticsSim::kNativeBase);
    // the ship is there again, but its crew is dead (the player sided with the scavengers)
    raiders.sites()[0].gone = false;
    raiders.setNativeGone("ironsides", true);
    raiders.ensureProvinces();
    CHECK(raiders.provinces()[at] != LogisticsSim::kNativeBase);
    raiders.setNativeGone("ironsides", false);
    raiders.ensureProvinces();
    CHECK(raiders.provinces()[at] == LogisticsSim::kNativeBase);
    // raiders who stand outdoors by a road make it dangerous; ones who stay inside do not
    Site yard = ship;
    yard.id = "yard";
    yard.name = "Yard";
    yard.pos = {10000, 1000};
    yard.native = "raiders";
    yard.people = {{10000, 1000}, {10500, 1200}};
    Site hall = yard;
    hall.id = "hall";
    hall.pos = {10000, -1000};
    hall.people.clear();  // all inside
    raiders.sites() = {yard};
    raiders.markProvincesStale();
    raiders.ensureProvinces();
    CHECK(raiders.placeDangerAt({10000, 0}) == 2);
    const EdgeIndex road = g.edgesAt(g.find("sanctuary"))[0];  // sanctuary - a, past the yard
    raiders.influence();
    CHECK(raiders.roadState(road) >= 1);
    raiders.sites() = {hall};
    raiders.markProvincesStale();
    raiders.ensureProvinces();
    CHECK(raiders.placeDangerAt({10000, 0}) == 0);
    // cleared in the game: nobody's, no danger; its people seen standing outdoors again
    // (the game keeps the Location cleared while outdoor cells respawn): theirs again,
    // and that is saved; seen gone again: cleared
    raiders.sites() = {yard};
    raiders.sites()[0].clearedInGame = true;
    raiders.markProvincesStale();
    raiders.ensureProvinces();
    CHECK(raiders.placeDangerAt({10000, 0}) == 0);
    CHECK(raiders.siteDisplayFaction(0).empty());
    CHECK(!raiders.notePeopleSeen(0, 0));  // nothing new
    CHECK(raiders.notePeopleSeen(0, 3));
    CHECK(raiders.placeDangerAt({10000, 0}) == 2);
    CHECK(raiders.siteDisplayFaction(0) == "raiders");
    {
        ByteWriter w;
        raiders.save(w);
        RoadGraph g3 = makeGraph();
        LogisticsSim loaded(g3, b, 183);
        loaded.threat().zones() = {raiderZone()};
        loaded.sites() = {yard};
        loaded.sites()[0].clearedInGame = true;
        ByteReader r(w.data());
        CHECK(loaded.load(r) && r.atEnd());
        CHECK(loaded.sites()[0].peopleBack);
        CHECK(loaded.placeDangerAt({10000, 0}) == 2);
    }
    CHECK(raiders.notePeopleSeen(0, 0));
    CHECK(raiders.placeDangerAt({10000, 0}) == 0);
    // a place the game no longer calls cleared needs no look
    raiders.sites()[0].clearedInGame = false;
    CHECK(!raiders.notePeopleSeen(0, 2));
}

// An assault on a place whose people stay partly inside: only the yard's share is out
// there; once the yard is taken the rest hold out inside (no guns, a harder fight), and
// the game clearing the place inside wins the assault (the sector is ours).
TEST(assault_fights_the_yard_then_inside) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 185);
    InfluenceZone camp = raiderZone();
    camp.location = "Fallout4.esm|0x5";
    camp.strength = 9.0;
    sim.threat().zones() = {camp};
    sim.threat().rebuild();
    Site den;
    den.id = "den";
    den.name = "Den";
    den.pos = {40000, 0};
    den.location = "Fallout4.esm|0x5";
    den.native = "raiders";
    den.people = {{40000, 500}};
    den.folkOut = 3;
    den.folkIn = 6;
    sim.sites() = {den};
    sim.markProvincesStale();
    sim.ensureProvinces();
    sim.returnTroops(60.0);
    sim.learnSector(sim.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto id = sim.sendOrder(LogisticsSim::OrderKind::Assault, "bridge_raiders", 60.0, 0.0, BattlePlan::Frontal);
    CHECK(id.has_value());
    const Battle* fight = id ? sim.battle(*id) : nullptr;
    CHECK(fight != nullptr);
    if (!fight) return;
    CHECK(fight->enemy > 0.0);
    CHECK_NEAR(fight->enemyInside, fight->enemy * 6.0 / 9.0, 1e-6);
    CHECK(!fight->fightingInside());
    // the 3D yard fight kills only those outside, and winning it leaves the inside to clear
    CHECK(sim.takeBattle3D(*id));
    const double inside = fight->enemyInside;
    CHECK(sim.resolveBattle3D(*id, 0.0, 1000.0, 1));
    fight = sim.battle(*id);
    CHECK(fight && fight->outcome == BattleOutcome::Ongoing && fight->fightingInside());
    CHECK(fight && fight->enemy >= inside - 1e-6);
    // inside rounds: no guns, a harder fight (the same men do worse than in the open)
    Battle open = *fight;
    open.enemyInside = 0.0;
    Battle in = *fight;
    for (int r = 0; r < 3 && open.outcome == BattleOutcome::Ongoing; ++r) sim.fightBattleRound(open);
    for (int r = 0; r < 3 && in.outcome == BattleOutcome::Ongoing; ++r) sim.fightBattleRound(in);
    CHECK(in.ours() <= open.ours() + 1e-9);
    // the game clears the place: the assault is won, the sector ours
    CHECK(!sim.zoneEmptied(0));
    CHECK(sim.threat().zones()[0].playerHeld);
    // Organized armies also hold out inside when their site has interior defenders,
    // and fight purely outdoors when folkIn is 0.
    CHECK(sim.zoneInsideShare(0) > 0.0);
    sim.threat().zones()[0].faction = "gunners";
    CHECK(sim.zoneInsideShare(0) > 0.0);
    sim.threat().zones()[0].faction = "brotherhood";
    CHECK(sim.zoneInsideShare(0) > 0.0);
    sim.sites()[0].folkIn = 0;
    CHECK(sim.zoneInsideShare(0) == 0.0);
}

// The ground: as a thing dropped from just above z would land (the highest surface no
// more than stepUp over z), the landscape or a floor laid on it; a marker floating 400 up
// finds the grass, a street level finds the street slab, off the grids nothing is known.
TEST(ground_is_where_a_dropped_thing_lands) {
    ConfigReport rep;
    GroundMap g;
    // 2 x 2 grid 100 apart: land 500 at x=0, 600 at x=100; a slab top 900 over x 40..60
    CHECK(loadGround(R"({"step": 100, "n": 2, "stepUp": 150,
        "floors": [[50, 50, 10, 60, 0, 900]],
        "grids": [{"id": "a", "node": 1, "x0": 0, "y0": 0, "water": 0, "h": [500, 600, 500, 600],
                   "pad": [10, 20, 505, 90]}, {"id": "a", "x0": 0, "y0": 0, "h": [1, 1, 1, 1]}]})", g, rep));
    CHECK(g.grids.size() == 2 && g.floors.size() == 1);
    const auto* node = g.nodeGrid("a");
    CHECK(node && node->hasPad && node->pad.x == 10.0 && node->padZ == 505.0 && node->padHeading == 90.0);
    CHECK_NEAR(*g.landAt({50, 10}), 550.0, 1e-6);
    CHECK_NEAR(*g.at({10, 10}, 1000.0), 510.0, 1e-6);  // a marker high up: the grass below
    CHECK_NEAR(*g.at({50, 50}, 880.0), 900.0, 1e-6);   // on the slab
    CHECK_NEAR(*g.at({50, 50}, 560.0), 550.0, 1e-6);   // under it: the ground there
    CHECK_NEAR(*g.at({50, 50}, 0.0), 550.0, 1e-6);     // from below all: the lowest
    CHECK(!g.at({500, 500}, 0.0));
    // standing on the slab (a street over the land) is on the ground; 300 over the land
    // with no floor there is not (a roof)
    CHECK(g.onSurface({50, 50}, 905.0, 60.0).value_or(false));
    CHECK(!g.onSurface({10, 10}, 810.0, 60.0).value_or(true));
    CHECK(g.onSurface({10, 10}, 515.0, 60.0).value_or(false));
}

// The whole map (world.bin): one cell's landscape, a slab, a wall and a road read back from
// the bytes tools/esm/world.py writes; the ground anywhere on the cell, things near a point
// found once each, nothing known off the cells; GroundMap asks it first.
TEST(world_map_reads_the_whole_land) {
    std::string b = "DPLW";
    auto put = [&](auto v) { b.append(reinterpret_cast<const char*>(&v), sizeof(v)); };
    put(std::uint32_t{1});
    put(450.0f);
    put(std::uint32_t{1});  // cells
    put(std::uint32_t{1});  // floors
    put(std::uint32_t{1});  // obstacles
    put(std::uint32_t{1});  // roads
    // cell (1, 0): land rising along x, 1000 + 10 per vertex (128 apart)
    put(std::int16_t{1});
    put(std::int16_t{0});
    put(300.0f);
    put(1000.0f);
    for (int j = 0; j < 33; ++j)
        for (int i = 0; i < 33; ++i) put(static_cast<std::uint16_t>(i * 10));
    auto shape = [&](float x, float y, float z, std::uint16_t hx, std::uint16_t hy, std::uint16_t tall,
                     std::uint16_t heading) {
        put(x);
        put(y);
        put(z);
        put(hx);
        put(hy);
        put(tall);
        put(heading);
    };
    shape(5000, 500, 1500, 100, 100, 40, 0);   // a slab whose top is 1540
    shape(6000, 2000, 1000, 50, 200, 300, 9000);  // a wall turned 90 degrees
    b.push_back(static_cast<char>(0));
    for (float v : {4096.0f, 3000.0f, 8192.0f, 3000.0f, 300.0f, 1000.0f, 1100.0f}) put(v);

    ConfigReport rep;
    WorldMap w;
    CHECK(loadWorld(b, w, rep) && rep.ok());
    CHECK(w.cellCount() == 1 && w.floorCount() == 1 && w.obstacleCount() == 1 && w.roadCount() == 1);
    CHECK_NEAR(*w.landAt({4096 + 64, 100}), 1005.0, 1e-3);  // halfway between vertex 0 and 1
    CHECK(!w.landAt({100, 100}));                             // off the cells
    CHECK_NEAR(*w.waterAt({5000, 100}), 300.0, 1e-6);
    CHECK_NEAR(*w.groundAt({5000, 500}, 1600.0), 1540.0, 1e-3);  // on the slab
    CHECK_NEAR(*w.groundAt({5000, 500}, 0.0), 1070.625, 1e-3);   // under it: the land
    CHECK(w.onSurface({5000, 500}, 1545.0, 30.0).value_or(false));
    // the wall turned 90 degrees: its long side runs along x
    const auto near = w.obstaclesNear({6150, 2000}, 10.0);
    CHECK(near.size() == 1 && contains(near[0]->shape, {6150, 2000}) && !contains(near[0]->shape, {6000, 2150}));
    CHECK(w.obstaclesNear({6000, 3000}, 100.0).empty());
    CHECK(w.roadsNear({6000, 3200}, 10.0).size() == 1 && w.roadsNear({6000, 4000}, 10.0).empty());
    // cut short: refused, nothing kept
    WorldMap cut;
    ConfigReport rep2;
    CHECK(!loadWorld(std::string_view(b).substr(0, b.size() - 4), cut, rep2) && cut.empty() && !rep2.ok());

    GroundMap g;
    g.world = std::make_shared<WorldMap>(w);
    CHECK(!g.empty());
    CHECK_NEAR(*g.at({5000, 500}, 1600.0), 1540.0, 1e-3);
    CHECK(!g.at({100, 100}, 0.0));
}

// One rule for every piece set down: the ground under its four corners and middle; it
// leans with a gentle slope (pitch for its front, roll for its right side, by its own
// heading), a level piece (a tent) needs flat ground, too steep, bumpy (a kerb under one
// corner) or wet ground turns it down.
TEST(pieces_sit_on_the_real_ground) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> rising{}, sea{};
    for (int j = 0; j < 33; ++j)
        for (int i = 0; i < 33; ++i) {
            rising[static_cast<std::size_t>(j * 33 + i)] = 1000.0f + 10.0f * i;  // up 10 every 128 along x
            sea[static_cast<std::size_t>(j * 33 + i)] = 100.0f;
        }
    world->addCell(0, 0, 0.0, rising);
    world->addCell(1, 0, 400.0, sea);  // under water
    Footprint kerb;
    kerb.center = {3000, 3000};
    kerb.halfX = kerb.halfY = 40;
    kerb.zMin = 1200;
    kerb.zMax = 1400;  // a block whose top stands 160 over the land
    world->addFloor(kerb);
    GroundMap g;
    g.world = world;
    const double slope = std::atan(10.0 / 128.0) * 180.0 / 3.14159265358979323846;
    PieceShape bag{100.0, 30.0, 0.0, 0.0, 60.0};

    auto f = fitToGround(g, {1000, 1000}, 0.0, 2000.0, bag, 15.0, 20.0);
    CHECK(f.ok && std::abs(f.roll - slope) < 0.01 && std::abs(f.pitch) < 0.01);
    CHECK_NEAR(f.z, 1000.0 + 1000.0 * 10.0 / 128.0 - 2.0, 0.01);
    f = fitToGround(g, {1000, 1000}, 90.0, 2000.0, bag, 15.0, 20.0);  // turned: the slope is ahead
    CHECK(f.ok && std::abs(f.pitch - slope) < 0.01 && std::abs(f.roll) < 0.01);
    f = fitToGround(g, {1000, 1000}, 0.0, 2000.0, bag, 3.0, 20.0);
    CHECK(!f.ok && f.why == "too steep");
    // a level piece: 200 across the slope is 15.6 of rise, flat enough; 600 is not
    f = fitToGround(g, {1000, 1000}, 0.0, 2000.0, bag, 0.0, 20.0);
    CHECK(f.ok && f.pitch == 0.0 && f.roll == 0.0 && f.spread < 24.0);
    f = fitToGround(g, {1000, 1000}, 0.0, 2000.0, PieceShape{300.0, 30.0, 0.0, 0.0, 60.0}, 0.0, 20.0);
    CHECK(!f.ok && f.why == "not flat");
    // a kerb under one corner
    f = fitToGround(g, {3000 + 100, 3000 + 30}, 0.0, 1500.0, bag, 15.0, 20.0);
    CHECK(!f.ok && f.why == "bumpy");
    f = fitToGround(g, {4096 + 1000, 1000}, 0.0, 2000.0, bag, 15.0, 20.0);
    CHECK(!f.ok && f.why == "water" && f.wet);
    f = fitToGround(g, {-1000, 1000}, 0.0, 2000.0, bag, 15.0, 20.0);
    CHECK(!f.ok && f.why == "off the known ground");
}

// A camp pitched from the place itself: the enemy to the north, a long building north of
// the sector's point, a road to the south. The fire stands south of the building (cover
// toward the enemy), off the road; tents behind the fire, watch posts out to the north;
// nothing touches the building, the road or another piece; the same order gives the same
// camp.
TEST(camp_is_pitched_from_the_place) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> flat{};
    flat.fill(1000.0f);
    for (int cx = 0; cx < 3; ++cx)
        for (int cy = 0; cy < 3; ++cy) world->addCell(cx, cy, 0.0, flat);
    GroundMap g;
    g.world = world;
    const Vec2 center{6144, 6144};
    Footprint building;
    building.center = {6144, 6144 + 700};
    building.halfX = 400;
    building.halfY = 150;
    building.zMin = 990;
    building.zMax = 1400;
    const std::vector<Footprint> obstacles{building};
    const std::vector<RoadSegment> roads{{{0, 6144 - 1500}, {12288, 6144 - 1500}, 300.0, 990.0, 1010.0}};
    std::vector<CampItem> kit{
        {CampRole::Flag, 1, 0.0, {24, 22, 0, 0, 217}},     {CampRole::Fire, 2, 0.0, {60, 60, 0, 0, 40}},
        {CampRole::Tent, 3, 0.0, {210, 138, 0, 0, 258}},   {CampRole::Bed, 4, 8.0, {40, 100, 0, 0, 20}},
        {CampRole::Crate, 5, 5.0, {40, 30, 0, 0, 60}},     {CampRole::Watch, 6, 6.0, {150, 75, 0, 0, 115}},
        {CampRole::Barrier, 7, 12.0, {72, 27, 0, 0, 67}}, {CampRole::Work, 8, 5.0, {40, 40, 0, 0, 100}}};
    CampOrder order;
    order.center = center;
    order.z = 1000;
    order.reach = 1200;
    order.enemyHeading = 0.0;
    order.tents = 2;
    order.beds = 4;
    order.crates = 2;
    order.watches = 2;
    order.barriers = 6;
    order.workers = 2;
    order.seed = 42;
    const CampPlan plan = planCamp(g, obstacles, roads, kit, order);
    CHECK(plan.ok);
    CHECK(plan.core.y < building.center.y - building.halfY);  // the building stands between it and the enemy
    CHECK(distance(plan.core, center) <= 1200.0);
    CHECK(plan.facing == 0.0);
    // the building is the wall in front: watch posts each get a 3-piece sandbag horseshoe (6 total)
    // the camp's brief: a front on new ground by a building (dug in, rows against the wall):
    // one tent of the two asked, the walls are the shelter
    CHECK(plan.brief.beds == BedLayout::WallRow && plan.brief.posture == CampPosture::DugIn);
    CHECK(plan.missing == 0 && plan.wanted == 1 + 1 + 1 + 4 + 2 + 2 + 6 + 2);
    CHECK(plan.watches.size() == 2);
    auto bearingOf = [](Vec2 a, Vec2 b) {
        double d = std::atan2(b.x - a.x, b.y - a.y) * 180.0 / 3.14159265358979323846;
        return d < 0 ? d + 360.0 : d;
    };
    auto off = [](double a, double b) {
        const double d = std::fmod(std::abs(a - b), 360.0);
        return d > 180.0 ? 360.0 - d : d;
    };
    std::vector<std::pair<Footprint, CampRole>> feet;
    int bedsUnderTents = 0;
    for (const auto& p : plan.pieces) {
        const auto& item = *std::find_if(kit.begin(), kit.end(), [&](const CampItem& k) { return k.role == p.role; });
        CHECK(p.at.placed && p.at.pitch == 0.0 && p.at.roll == 0.0);
        Footprint f;
        f.center = p.at.pos;
        f.halfX = item.shape.halfX;
        f.halfY = item.shape.halfY;
        f.heading = p.at.heading;
        f.zMin = p.at.z + 8;
        f.zMax = p.at.z + item.shape.height;
        CHECK(!overlaps(f, building, 0.0));
        CHECK(std::abs(f.center.y - (6144 - 1500)) > 300.0 + std::max(f.halfX, f.halfY));  // off the road
        for (const auto& [o, role] : feet) {
            if (p.role == CampRole::Bed && role == CampRole::Tent && overlaps(f, o, 0.0)) {
                ++bedsUnderTents;  // a bedroll under its tent
                continue;
            }
            if (p.role == CampRole::Barrier && role == CampRole::Barrier && !overlaps(f, o, -11.0)) continue;
            CHECK(!overlaps(f, o, 0.0));
        }
        feet.push_back({f, p.role});
        if (p.role == CampRole::Tent) CHECK(off(bearingOf(plan.core, p.at.pos), 180.0) <= 115.0);
        if (p.role == CampRole::Watch) CHECK(off(bearingOf(plan.core, p.at.pos), 0.0) <= 80.0);
    }
    CHECK(bedsUnderTents == 2);  // 1 tent, 2 bedrolls under it
    int bedsByTheWall = 0;       // the other two against the building's south face
    for (const auto& p : plan.pieces)
        if (p.role == CampRole::Bed && std::abs(p.at.pos.y - (building.center.y - building.halfY)) < 130.0) ++bedsByTheWall;
    CHECK(bedsByTheWall == 2);
    const CampPlan again = planCamp(g, obstacles, roads, kit, order);
    CHECK(again.core.x == plan.core.x && again.core.y == plan.core.y && again.pieces.size() == plan.pieces.size());
    // nowhere to pitch it (all under water): no camp, and why
    auto sea = std::make_shared<WorldMap>();
    for (int cx = 0; cx < 3; ++cx)
        for (int cy = 0; cy < 3; ++cy) sea->addCell(cx, cy, 2000.0, flat);
    GroundMap wet;
    wet.world = sea;
    const CampPlan none = planCamp(wet, {}, {}, kit, order);
    CHECK(!none.ok && !none.why.empty());
}

// A checkpoint set slides along the road to the choke (two buildings 100 off the asphalt,
// 400 up the road) and, with the ground known, each piece sits on it: a barrier leans with
// the road's rise, its z on the land; a tall tower stands level.
TEST(checkpoint_set_takes_the_choke_on_the_real_ground) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> rising{};
    for (int j = 0; j < 33; ++j)
        for (int i = 0; i < 33; ++i) rising[static_cast<std::size_t>(j * 33 + i)] = 1000.0f + 10.0f * j;  // up 10 per 128 north
    for (int cx = -1; cx <= 0; ++cx)
        for (int cy = -1; cy <= 0; ++cy) world->addCell(cx, cy, 0.0, rising);
    GroundMap g;
    g.world = world;
    RoadSpot road;
    road.found = true;
    road.pos = {0, -2000};
    road.heading = 0.0;  // runs north
    road.halfWidth = 300.0;
    road.slides = {0.0, 200.0, -200.0, 400.0, -400.0};
    auto building = [](double x) {
        Footprint f;
        f.center = {x, -1600};
        f.halfX = 200;
        f.halfY = 150;
        f.zMin = 900;
        f.zMax = 1600;
        return f;
    };
    const std::vector<Footprint> obstacles{building(-600), building(600)};
    std::vector<SetPiece> layout(2);
    layout[0].form = 1;  // a barrier on the road
    layout[1].form = 2;  // a tower on the shoulder, clear of the buildings' line
    layout[1].x = 450;
    layout[1].y = -500;
    const std::vector<PieceShape> shapes{{64, 24, 0, 0, 64}, {150, 200, 0, 0, 240}};
    const SetPlan flat = planCheckpointSet(road, 1000.0, layout, shapes, obstacles, {}, 376.0);
    CHECK(!flat.grounded && flat.slide == 400.0 && flat.passage < 900.0);
    const SetPlan plan = planCheckpointSet(road, 1000.0, layout, shapes, obstacles, {}, 376.0, &g);
    CHECK(plan.grounded && plan.slide == 400.0);
    CHECK(plan.pieces[0].placed && std::abs(plan.pieces[0].pos.y - (-1600.0)) < 1.0);
    const double rise = std::atan(10.0 / 128.0) * 180.0 / 3.14159265358979323846;
    CHECK(std::abs(plan.pieces[0].pitch - rise) < 0.01 && std::abs(plan.pieces[0].roll) < 0.01);
    CHECK_NEAR(plan.pieces[0].z, *world->landAt({0, -1600}) - 2.0, 0.5);
    CHECK(plan.pieces[1].placed && plan.pieces[1].pitch == 0.0 && plan.pieces[1].roll == 0.0);  // level, 240 tall
    CHECK(setPieceTilt(shapes[1]) == 0.0 && setPieceTilt(shapes[0]) == 10.0);
}

// A checkpoint from its tier's own pieces, each by its role: the block at the choke (two
// buildings 400 up the road) in two staggered lines with a lane through, the watch post at
// the road's edge looking down the road toward the enemy (north), walls by it, the camp off
// the road and out of the diner's yard (its tables), every piece once, the same each time.
TEST(checkpoint_laid_out_by_roles) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> flat{};
    flat.fill(1000.0f);
    for (int cx = -1; cx <= 0; ++cx)
        for (int cy = -1; cy <= 0; ++cy) world->addCell(cx, cy, 0.0, flat);
    GroundMap g;
    g.world = world;
    Balance b;
    PostOrder o;
    o.road.found = true;
    o.road.pos = {0, -2400};
    o.road.heading = 180.0;  // the map's road runs south; the enemy is north
    o.road.halfWidth = 300.0;
    o.road.slides = {0.0, 200.0, -200.0, 400.0, -400.0};
    o.z = 1000.0;
    o.enemyHeading = 0.0;
    o.seed = 7;
    auto add = [&](std::uint32_t form, PieceShape s, int n) {
        for (int i = 0; i < n; ++i) {
            const CampRole r = postRoleOf(b, form, s);
            o.pieces.push_back({r, form, roleTilt(r), s});
        }
    };
    add(0x1E02, {64, 24, 0, 0, 64}, 8);      // jersey barriers: block
    add(0x1A90C4, {153, 73, 0, 0, 115}, 1);  // guard post: watch
    add(0x72A0C, {72, 27, 0, 0, 67}, 2);     // sandbags: walls by it
    add(0x16BD74, {24, 22, 0, 0, 217}, 1);   // flag
    add(0x10C3B6, {23, 91, 0, 0, 157}, 1);   // fire
    add(0xD75BC, {35, 68, 0, 0, 14}, 2);     // bedrolls
    add(0x211F5, {25, 28, 0, 0, 51}, 1);     // crate
    add(0x8E7C5, {14, 9, 0, 0, 50}, 1);      // oil lamp: light
    add(0x32575, {0, 0, 0, 0, 0}, 1);        // a sitting marker: seat
    CHECK(o.pieces[0].role == CampRole::Block && o.pieces[8].role == CampRole::Watch && o.pieces[9].role == CampRole::Barrier);
    CHECK(o.pieces.back().role == CampRole::Seat && o.pieces[o.pieces.size() - 2].role == CampRole::Light);
    auto building = [](double x) {
        Footprint f;
        f.center = {x, -2000};
        f.halfX = 200;
        f.halfY = 150;
        f.zMin = 900;
        f.zMax = 1600;
        return f;
    };
    const std::vector<Footprint> obstacles{building(-600), building(600)};
    Footprint tables;  // the diner's yard, east of the road behind the post
    tables.center = {900, -2600};
    tables.halfX = 250;
    tables.halfY = 250;
    tables.zMin = 1000;
    tables.zMax = 1060;
    const std::vector<RoadSegment> roads{{{0, 0}, {0, -4096}, 300.0, 990.0, 1010.0}};
    const PostPlan p = planPost(g, obstacles, roads, o, {tables});
    CHECK(p.ok && p.slide == -400.0 && std::abs(p.gatePos.y - (-2000.0)) < 1.0);  // up the road to the choke
    CHECK(p.facing == 0.0 && p.pieces.size() == o.pieces.size());
    int ahead = 0, behind = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        const auto& q = p.pieces[i];
        CHECK(q.placed && std::abs(q.pos.x) <= 300.0 + 120.0 && (q.heading <= 5.0 || q.heading >= 355.0));
        (q.pos.y > p.gatePos.y ? ahead : behind)++;
    }
    CHECK(ahead >= 2 && behind >= 2);  // two lines
    // a lane 280 wide on the asphalt through each line at the gate: the front open at the
    // right (east), the back at the left
    for (std::size_t i = 0; i < 8; ++i) {
        const auto& q = p.pieces[i];
        if (std::abs(q.pos.y - p.gatePos.y) > 300.0) continue;  // the line further out
        if (q.pos.y > p.gatePos.y) CHECK(q.pos.x + 64.0 <= 300.0 - 280.0 + 40.0);
        else CHECK(q.pos.x - 64.0 >= -300.0 + 280.0 - 40.0);
    }
    const auto& watch = p.pieces[8];
    CHECK(watch.placed && std::abs(watch.pos.x) > 300.0 && std::abs(watch.pos.x) < 900.0 && watch.heading == 0.0);
    CHECK(p.watches.size() == 1 && p.pieces[9].placed && distance(p.pieces[9].pos, watch.pos) < 300.0);
    for (std::size_t i = 11; i < p.pieces.size(); ++i) {
        const auto& q = p.pieces[i];
        if (!q.placed) continue;
        CHECK(std::abs(q.pos.x) > 300.0);  // off the road
        CHECK(!(std::abs(q.pos.x - tables.center.x) < 250.0 + 150.0 && std::abs(q.pos.y - tables.center.y) < 250.0 + 150.0));
    }
    CHECK(p.missing <= 1 && p.guards.size() == 1 + 3 + 1);
    const PostPlan again = planPost(g, obstacles, roads, o, {tables});
    CHECK(again.pieces[12].pos.x == p.pieces[12].pos.x && again.core.y == p.core.y);
}

// A post's sleeping follows its men, not its tier (a bedroll each, a tent over two, none for
// an empty post); a wall flag hangs on a building's face by the gate, and with no wall near
// it is left out rather than standing alone.
TEST(post_beds_by_men_and_flags_on_walls) {
    Balance b;
    std::vector<SetPiece> layout(6);
    layout[0].form = 0x1E02;
    layout[1].form = 0x1E02;
    layout[2].form = 0x64130;  // a tent
    layout[3].form = 0xD75BC;  // three bedrolls
    layout[4].form = 0xD75BC;
    layout[5].form = 0xD75BC;
    auto countOf = [&](const std::vector<SetPiece>& l, std::uint32_t f) {
        return static_cast<int>(std::count_if(l.begin(), l.end(), [&](const SetPiece& p) { return p.form == f; }));
    };
    const auto five = postLayoutForMen(b, layout, 5, 1, 2);
    CHECK(countOf(five, 0xD75BC) == 5 && countOf(five, 0x64130) == 2 && countOf(five, 0x1E02) == 2);
    const auto none = postLayoutForMen(b, layout, 0, 1, 2);
    CHECK(countOf(none, 0xD75BC) == 0 && countOf(none, 0x64130) == 0 && none.size() == 2);

    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> flat{};
    flat.fill(1000.0f);
    for (int cx = -1; cx <= 0; ++cx)
        for (int cy = -1; cy <= 0; ++cy) world->addCell(cx, cy, 0.0, flat);
    GroundMap g;
    g.world = world;
    PostOrder o;
    o.road.found = true;
    o.road.pos = {0, -2000};
    o.road.heading = 0.0;
    o.road.halfWidth = 300.0;
    o.z = 1000.0;
    const PieceShape banner{95, 7, 0, 0, 104};
    o.pieces.push_back({CampRole::WallFlag, 0x16BD71, 0.0, banner});
    Footprint house;
    house.center = {800, -2000};
    house.halfX = 200;
    house.halfY = 300;
    house.zMin = 990;
    house.zMax = 1500;
    const PostPlan hung = planPost(g, {house}, {}, o);
    CHECK(hung.pieces[0].placed);
    // against one of its faces: just outside the house, z off the ground
    const auto& f = hung.pieces[0];
    const double dx = std::abs(f.pos.x - house.center.x), dy = std::abs(f.pos.y - house.center.y);
    CHECK((std::abs(dx - (200 + 7 + 1.5)) < 1.0 && dy <= 300) || (std::abs(dy - (300 + 7 + 1.5)) < 1.0 && dx <= 200));
    CHECK(std::abs(f.z - 1060.0) < 1.0);
    const PostPlan alone = planPost(g, {}, {}, o);
    CHECK(!alone.pieces[0].placed && alone.missing == 1);
}

// A post the player takes by himself stands empty: men sent from the reserve walk there and
// hold it on arrival; with nobody sent (or sent too late) the side it was taken from takes
// it back after postRetakeHours, the late men coming home; the state survives a save.
TEST(post_taken_empty_is_manned_or_retaken) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    b.postRetakeHours = 12.0;
    auto drained = [](LogisticsSim& sim, EventType t) {
        int n = 0;
        for (const auto& e : sim.drainEvents()) n += e.type == t ? 1 : 0;
        return n;
    };
    auto setup = [&](LogisticsSim& sim) {
        InfluenceZone gunners = raiderZone();
        gunners.faction = "gunners";
        gunners.center = {30000, 10000};  // within postRetakeReach of n1
        sim.threat().zones() = {gunners};
        sim.threat().rebuild();
        sim.updateZoneActivity();
        sim.setOwnedSettlements({"sanctuary"});
        sim.returnTroops(20.0);
        CHECK(sim.addEnemyPost("n1", "gunners", 1));
        CHECK(sim.postClearedByPlayer("n1"));
    };
    // men sent in time
    LogisticsSim sim(g, b, 31);
    setup(sim);
    const double pool = sim.manpower();
    const double hours = sim.sendMenToPost("n1");
    CHECK(hours > 0.0 && hours < 12.0);
    CHECK(sim.sendMenToPost("n1") == -1.0);  // already on the way
    CHECK_NEAR(sim.manpower(), pool - b.checkpointTiers[1].troops, 1e-9);
    ByteWriter w;
    sim.save(w);
    RoadGraph g2 = makeGraph();
    LogisticsSim back(g2, b, 32);
    InfluenceZone gunners = raiderZone();
    gunners.faction = "gunners";
    back.threat().zones() = {gunners};
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.postAt("n1") && back.postAt("n1")->unclaimed && back.postAt("n1")->menComing > 0.0);
    sim.advance(hours + 0.5);
    CHECK(sim.postAt("n1") && !sim.postAt("n1")->unclaimed && sim.postAt("n1")->manned());
    CHECK_NEAR(sim.postAt("n1")->troops, b.checkpointTiers[1].troops, 1e-9);
    CHECK(drained(sim, EventType::PostManned) == 1);
    // nobody sent: theirs again after 12 h
    LogisticsSim left(g, b, 33);
    setup(left);
    left.advance(11.0);
    CHECK(left.postAt("n1") && left.postAt("n1")->faction.empty());
    left.advance(2.0);
    CHECK(left.postAt("n1") && left.postAt("n1")->faction == "gunners");
    CHECK(drained(left, EventType::PostRetaken) == 1);
    // sent too late (more than 12 h away): they take it first, our men come home
    b.postRetakeHours = 0.1;  // (set at the capture)
    LogisticsSim late(g, b, 34);
    setup(late);
    const double before = late.manpower();
    CHECK(late.sendMenToPost("n1") > 0.1);
    late.advance(0.2);
    CHECK(late.postAt("n1") && late.postAt("n1")->faction == "gunners");
    CHECK_NEAR(late.manpower(), before, 1e-9);
}

// What a held sector's camp has: 9 men are 2 on watch (one post a 5), a bedroll each for
// the other 7 and a tent over every two (3 at most), crates, sandbags at the posts and a
// short line, facing the nearest enemy
// sector (east); captives at work; capped by the men shown; kits from balance.json.
TEST(camp_order_from_the_garrison) {
    RoadGraph g = makeGraph();
    Balance b;
    LogisticsSim sim(g, b, 1);
    InfluenceZone ours = raiderZone();
    ours.id = "ours";
    ours.center = {0, 0};
    ours.playerHeld = true;
    ours.garrison = 9.0;
    InfluenceZone enemy = raiderZone();
    enemy.id = "enemy";
    enemy.center = {20000, 0};
    sim.threat().zones() = {ours, enemy};
    sim.threat().rebuild();
    sim.updateZoneActivity();
    CampOrder o = sim.campOrderFor(0, 12);
    CHECK(o.watches == 2 && o.tents == 3 && o.beds == 7 && o.crates == 3);
    CHECK(o.barriers == 2 * 2 + 3 && o.fire && o.flag && o.workers == 0);
    CHECK(o.enemyHeading && std::abs(*o.enemyHeading - 90.0) < 1e-6);
    CHECK(o.seed == sim.campOrderFor(0, 12).seed && o.seed != sim.campOrderFor(1, 12).seed);
    o = sim.campOrderFor(0, 3);  // only 3 shown
    CHECK(o.watches == 1 && o.tents == 1 && o.beds == 2);

    Balance kb;
    ConfigReport rep;
    CHECK(loadBalance(R"({"campKits": {"gunners": [{"role": "tent", "form": "0x2039EC", "tilt": 0},
        {"role": "bunk", "form": "0x1"}, {"role": "barrier", "form": "0x72A0C", "tilt": 12}]}, "campMaxTents": 5})", kb, rep));
    CHECK(kb.campKits.size() == 1 && kb.campKits[0].faction == "gunners" && kb.campKits[0].items.size() == 3);
    CHECK(kb.campMaxTents == 5 && kb.campKit("minutemen") == &kb.campKits[0]);  // none of its own: the first
    const auto items = campItemsOf(kb.campKits[0], [](std::uint32_t) { return PieceShape{50, 50, 0, 0, 100}; });
    CHECK(items.size() == 2 && items[0].role == CampRole::Tent && items[1].maxTilt == 12.0);  // "bunk" is no role
}

// The player inside the place: the game's own people there stand for those inside (one a
// head; fewer in the sim = some found dead, more = extras), no hourly inside rounds while
// he is in, each kill counts once, all dead (or the last few giving up) takes the place.
TEST(player_inside_counts_the_game_people_once) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    auto setup = [&](LogisticsSim& sim, double strength, const char* faction = "raiders") {
        InfluenceZone camp = raiderZone();
        camp.faction = faction;
        camp.location = "Fallout4.esm|0x5";
        camp.strength = strength;
        sim.threat().zones() = {camp};
        sim.threat().rebuild();
        Site den;
        den.id = "den";
        den.name = "Den";
        den.pos = {40000, 0};
        den.location = "Fallout4.esm|0x5";
        den.native = "raiders";
        den.people = {{40000, 500}};
        den.folkOut = 3;
        den.folkIn = 6;
        sim.sites() = {den};
        sim.markProvincesStale();
        sim.ensureProvinces();
        sim.returnTroops(60.0);
        const auto id = sim.sendOrder(LogisticsSim::OrderKind::Assault, "bridge_raiders", 60.0, 0.0, BattlePlan::Frontal,
                                      LogisticsSim::OrderIssuer::Simulation);
        if (!id || !sim.takeBattle3D(*id) || !sim.resolveBattle3D(*id, 0.0, 1000.0, 1)) return 0u;
        return *id;
    };
    LogisticsSim sim(g, b, 186);
    const auto id = setup(sim, 9.0);
    CHECK(id != 0u);
    const Battle* fight = sim.battle(id);
    CHECK(fight && fight->fightingInside());
    if (!fight) return;
    const double inside = fight->enemyInside;
    // the game has 4 inside: they stand for those inside when the battle began; with no
    // fight inside yet none is found dead; those who ran in from the yard come as extras
    const auto in = sim.enterInside(id, 4, 0);
    CHECK(in.ok);
    const double original = fight->insideOriginal;
    CHECK(original > 0.0);
    const double heads = 4.0 * inside / original;
    if (heads >= 4.0) {
        CHECK(in.sweep == 0.0 && in.extras == std::min(b.insideExtrasMax, static_cast<int>(std::lround(heads - 4.0))));
    } else {
        CHECK(in.extras == 0 && std::abs(in.sweep - (1.0 - heads / 4.0)) < 1e-9);
    }
    CHECK(in.heads >= 1);
    // no inside rounds while he is in (he reports every tick)
    for (int h = 0; h < 4; ++h) {
        sim.advance(0.5);
        CHECK(sim.insideReport(id, 0, 0.0, false) == 1);
    }
    fight = sim.battle(id);
    CHECK(fight && std::abs(fight->enemyInside - inside) < 1e-9);
    // a kill counts once; saved and loaded, the count holds
    CHECK(sim.insideReport(id, 1, 1.0, false) == 1);
    fight = sim.battle(id);
    CHECK(fight && std::abs(fight->insideHeads - (in.heads - 1)) < 1e-9);
    CHECK(fight && fight->enemyInside < inside);
    ByteWriter w;
    sim.save(w);
    LogisticsSim back(g, b, 186);
    InfluenceZone camp = raiderZone();
    camp.location = "Fallout4.esm|0x5";
    back.threat().zones() = {camp};
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    const Battle* again = back.battle(id);
    CHECK(again && std::abs(again->insideHeads - (in.heads - 1)) < 1e-9 && again->insideStartHeads == in.heads);
    // the rest killed: the place is ours
    CHECK(sim.insideReport(id, in.heads - 1, 0.0, true) == 2);
    CHECK(sim.battle(id) == nullptr || sim.battle(id)->outcome == BattleOutcome::Won);

    // He leaves: our men's rounds go on; back in, those they killed meanwhile are found dead.
    LogisticsSim out(g, b, 187);
    const auto id2 = setup(out, 30.0);
    CHECK(id2 != 0u);
    const auto first = out.enterInside(id2, 6, 0);
    CHECK(first.ok && first.heads >= 1);
    CHECK(out.leaveInside(id2));
    out.advance(2.0);
    const Battle* f2 = out.battle(id2);
    if (f2 && f2->outcome == BattleOutcome::Ongoing && f2->enemyInside >= 0.5) {
        const auto second = out.enterInside(id2, 6, 2);
        CHECK(second.ok && second.sweep > 0.0 && second.heads < first.heads);
        CHECK(second.extras <= 2);
        // the last few give up once none stands where he is
        const Battle* f3 = out.battle(id2);
        CHECK(f3 != nullptr);
        if (f3) {
            const double giveUp = std::max(1.0, f3->insideStartHeads * b.insideGiveUpShare);
            const int n = std::max(0, static_cast<int>(std::ceil(f3->insideHeads - giveUp)));
            const bool someLeft = f3->insideHeads - n >= 0.5;
            CHECK(out.insideReport(id2, n, 0.0, false) == (someLeft ? 1 : 2));
            if (someLeft) CHECK(out.insideReport(id2, 0, 0.0, true) == 2);
        }
    }

    // Super mutants never give up (lore): with one left and none in the room, the place
    // is not theirs to yield; only all dead takes it.
    LogisticsSim mutants(g, b, 189);
    const auto id3 = setup(mutants, 9.0, "supermutants");
    CHECK(id3 != 0u);
    const auto m = mutants.enterInside(id3, 6, 0);
    if (m.ok && m.heads >= 2) {
        const Battle* f4 = mutants.battle(id3);
        const int n = f4 ? std::max(0, static_cast<int>(std::ceil(f4->insideHeads)) - 1) : 0;
        CHECK(mutants.insideReport(id3, n, 0.0, true) == 1);  // one still in there somewhere
        CHECK(mutants.insideReport(id3, 1, 0.0, true) == 2);  // all dead
    }
}

// A friendly people's grounds are what the game draws as its Location (exterior cells),
// not only 2000 round its marker: an army's sector covering them does not take them.
TEST(friendly_town_holds_its_location_cells) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 186);
    InfluenceZone gunners = raiderZone();
    gunners.id = "quincy";
    gunners.faction = "gunners";
    sim.threat().zones() = {gunners};
    sim.threat().rebuild();
    Site garage;
    garage.id = "atom_cats_garage";
    garage.name = "Atom Cats Garage";
    garage.pos = {44000, 1000};
    garage.native = "atomcats";
    garage.people = {{44000, 1000}};
    garage.folkOut = 7;
    sim.sites() = {garage};
    sim.markProvincesStale();
    sim.ensureProvinces();
    const auto yard = static_cast<std::size_t>(sim.provinceAt({41500, 3600}));  // 3500 from the marker
    const auto road = static_cast<std::size_t>(sim.provinceAt({41500, -3000}));
    CHECK(sim.provinces()[yard] == 1);  // without its grounds the Gunners' sector has it
    sim.sites()[0].grounds = {{10, 0}};   // x 40960..45056, y 0..4096
    sim.markProvincesStale();
    sim.ensureProvinces();
    CHECK(sim.provinces()[yard] == LogisticsSim::kNativeBase);
    CHECK(sim.provinces()[road] == 1);   // beyond its grounds: still the Gunners'
}

// A DLC's place (sites.json "needs": the Nuka-World Transit Center) is there only while
// that plugin is loaded.
TEST(dlc_place_only_with_its_plugin) {
    ConfigReport rep;
    std::vector<Site> sites;
    CHECK(loadSites(R"({"sites": [{"id": "nw", "name": "Nuka-World Transit Center", "pos": [-111604, 20805],
        "needs": "DLCNukaWorld.esm"}, {"id": "plain", "name": "Plain", "pos": [0, 0]}]})", sites, rep));
    CHECK(sites.size() == 2 && sites[0].skipped && !sites[1].skipped);
    RoadGraph g = makeGraph();
    Balance b;
    LogisticsSim sim(g, b, 188);
    sim.sites() = sites;
    sim.setModPresent("DLCNukaWorld.esm", true);
    CHECK(!sim.sites()[0].skipped && !sim.sites()[1].skipped);
    sim.setModPresent("DLCNukaWorld.esm", false);
    CHECK(sim.sites()[0].skipped);
}

// An army with a place of its own holds that place and where its people stand, as anyone
// does; the rest of its sector is a claim (the pale wash), not its ground. With no place
// (a field camp) it still holds its sector.
TEST(army_holds_its_places_not_its_whole_sector) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    b.landPerHead = 0.0;  // no spread over nobody's land in this test
    LogisticsSim sim(g, b, 187);
    InfluenceZone quincy = raiderZone();
    quincy.id = "quincy";
    quincy.name = "Quincy";
    quincy.faction = "gunners";
    quincy.radius = 24000.0;
    sim.threat().zones() = {quincy};
    sim.threat().rebuild();
    const Vec2 c = quincy.center;
    sim.markProvincesStale();
    sim.ensureProvinces();
    const auto at = static_cast<std::size_t>(sim.provinceAt(c));
    const auto far = static_cast<std::size_t>(sim.provinceAt({c.x + 12000.0, c.y}));
    CHECK(sim.provinces()[far] == 1);  // no place of its own: the whole sector
    Site ruins;
    ruins.id = "quincy_ruins";
    ruins.name = "Quincy";
    ruins.pos = c;
    ruins.native = "gunners";
    ruins.people = {{c.x + 500.0, c.y}};
    ruins.folkOut = 15;
    sim.sites() = {ruins};
    sim.markProvincesStale();
    sim.ensureProvinces();
    CHECK(sim.provinces()[at] == 1);    // its place
    CHECK(sim.provinces()[far] != 1);   // 12000 out: only claimed
}

// A quest faction at peace with us keeps its own place (its sector makes no war, yet the
// place is not nobody's); a destroyed one holds nothing, its seat nor its people's places.
TEST(friendly_faction_keeps_its_place_destroyed_one_holds_nothing) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 184);
    InfluenceZone hq = raiderZone();
    hq.id = "old_north";
    hq.name = "Old North Church";
    hq.faction = "railroad";
    hq.home = true;
    hq.location = "Fallout4.esm|0x1";
    sim.threat().zones() = {hq};
    sim.threat().rebuild();
    Site church;
    church.id = "old_north_church";
    church.name = "Old North Church";
    church.pos = {40000, 0};
    church.location = "Fallout4.esm|0x1";
    Site airport = church;
    airport.id = "airport";
    airport.name = "Airport";
    airport.pos = {60000, 20000};
    airport.location.clear();
    airport.native = "brotherhood";
    airport.people = {{60000, 20000}};
    sim.sites() = {church, airport};
    sim.setFactionStanding("railroad", FactionStanding::Friendly);
    sim.setFactionStanding("brotherhood", FactionStanding::Friendly);
    sim.markProvincesStale();
    sim.ensureProvinces();
    const auto churchCell = static_cast<std::size_t>(sim.provinceAt({40000, 0}));
    const auto airportCell = static_cast<std::size_t>(sim.provinceAt({60000, 20000}));
    CHECK(sim.threat().zones()[0].activity <= 0.0);  // no war with friends
    CHECK(sim.provinces()[churchCell] == 1);         // yet the church is the Railroad's
    CHECK(sim.provinceOwnerName(sim.provinces()[churchCell]) == "railroad");
    CHECK(sim.provinces()[airportCell] == LogisticsSim::kNativeBase);
    // only round the place, not its whole sector
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({40000, 9000}))] != 1);
    // destroyed: the seat and the Brotherhood's places hold nothing
    sim.setFactionStanding("railroad", FactionStanding::Destroyed);
    sim.setFactionStanding("brotherhood", FactionStanding::Destroyed);
    sim.markProvincesStale();
    sim.ensureProvinces();
    CHECK(sim.provinces()[churchCell] != 1);
    CHECK(sim.provinces()[airportCell] != LogisticsSim::kNativeBase);
    CHECK(sim.siteDisplayFaction(1).empty());

    // Settlers at home keep their grounds though a camp of ours stands next door (the camp
    // keeps its own ground round it)
    Site farm;
    farm.id = "peabody";
    farm.name = "Peabody House";
    farm.pos = {20000, 20000};
    farm.native = "settlers";
    farm.people = {{20000, 20000}};
    farm.folkOut = 2;
    sim.sites() = {farm};
    Foothold camp;
    camp.id = "camp";
    camp.pos = {22900, 20000};
    camp.active = true;
    sim.footholds() = {camp};
    sim.markProvincesStale();
    sim.ensureProvinces();
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({20000, 20000}))] == LogisticsSim::kNativeBase);
    CHECK(sim.provinces()[static_cast<std::size_t>(sim.provinceAt({22900, 20000}))] == 0);
}

// Only an army can ring us (raiders cannot); our men hold while the General is there,
// break out by order, and those who give up are prisoners freed when we take the place.
TEST(only_armies_ring_us_and_prisoners_come_back) {
    auto build = [] {
        RoadGraph g;
        g.addNode({"home", "Home", NodeKind::Settlement, {0, 0}, 0.0, "", ""});
        g.addNode({"g", "Gunner Camp", NodeKind::Junction, {20000, 0}, 0.0, "", ""});
        g.addNode({"m", "Our Hill", NodeKind::Junction, {40000, 0}, 0.0, "", ""});
        g.addEdge("home", "g", RoadKind::Street);
        g.addEdge("g", "m", RoadKind::Street);
        return g;
    };
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    b.encircleSurrenderPerDay = 1e9;
    b.encircleSurrenderDays = 1.0;
    auto setUp = [&](LogisticsSim& sim, const std::string& enemy) {
        InfluenceZone camp = raiderZone();
        camp.id = "camp";
        camp.faction = enemy;
        camp.center = {20000, 0};
        camp.radius = 5000;
        InfluenceZone hill = camp;
        hill.id = "hill";
        hill.faction = "raiders";
        hill.center = {40000, 0};
        hill.playerHeld = true;
        hill.modifier = 0.0;
        hill.garrison = 10.0;
        sim.threat().zones() = {camp, hill};
        sim.threat().rebuild();
        sim.setOwnedSettlements({"home"});
    };
    // Raiders between us and home: a dangerous road, no ring.
    RoadGraph g1 = build();
    LogisticsSim raiders(g1, b, 151);
    setUp(raiders, "raiders");
    raiders.advance(30.0);
    CHECK(raiders.encircledDays(1) == 0.0 && raiders.threat().zones()[1].playerHeld);
    // Gunners ring us. While the General stands there, nobody is lost or gives up.
    RoadGraph g2 = build();
    LogisticsSim sim(g2, b, 152);
    setUp(sim, "gunners");
    sim.setPlayerSpot({40000, 0}, true);
    sim.advance(48.0);
    CHECK(sim.encircledDays(1) > 1.0 && sim.threat().zones()[1].playerHeld);
    CHECK_NEAR(sim.threat().zones()[1].garrison, 10.0, 1e-9);
    // He leaves: they give up, prisoners of the Gunners.
    sim.setPlayerSpot({0, 0}, true);
    sim.advance(2.0);
    CHECK(!sim.threat().zones()[1].playerHeld);
    CHECK(sim.prisonersAt(0) >= 9.0);
    ByteWriter w;
    sim.save(w);
    RoadGraph g3 = build();
    LogisticsSim back(g3, b, 153);
    back.threat().zones() = sim.threat().zones();
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK_NEAR(back.prisonersAt(0), sim.prisonersAt(0), 1e-9);
    // We take the Gunner camp: they come home.
    const double before = sim.manpower();
    sim.threat().zones()[0].playerHeld = true;
    sim.advance(1.0);
    CHECK(sim.prisonersAt(0) == 0.0 && sim.manpower() >= before + 9.0);
    // Breaking out by order: half come home, the hill is lost.
    RoadGraph g4 = build();
    LogisticsSim out(g4, b, 154);
    setUp(out, "gunners");
    out.advance(2.0);
    const double pool = out.manpower();
    CHECK(out.breakOut(1));
    CHECK(!out.threat().zones()[1].playerHeld && out.manpower() >= pool + 4.0);
    CHECK(!out.breakOut(1));
}

TEST(v25_roadside_split_preview_and_rollback) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b, 201);
    const std::size_t baseNodes = g.nodeCount();
    const std::size_t baseEdges = g.edgeCount();

    const auto preview = sim.previewRoadside({10000, 500});
    CHECK(preview.valid && preview.existingNode.empty());
    CHECK(g.nodeCount() == baseNodes);  // preview does not mutate graph

    const std::string rs = sim.roadsideSite({10000, 500});
    CHECK(!rs.empty() && g.nodeCount() == baseNodes + 1 && g.edgeCount() == baseEdges + 2);
    const EdgeIndex parent = g.edgeCount() >= 2 ? g.edge(baseEdges).splitOf : kInvalidEdge;
    CHECK(parent != kInvalidEdge && g.edge(parent).split);

    CHECK(sim.rollbackRoadside(rs));
    CHECK(g.nodeCount() == baseNodes && g.edgeCount() == baseEdges && !g.edge(parent).split);
}

TEST(v25_battle_zero_defenders_no_rout_siege_and_night_raid) {
    Balance b;
    Battle empty;
    empty.minutemen = 0.0;
    empty.synths = 0.0;
    empty.enemy = 0.0;
    empty.enemyMorale = 0.0;
    empty.fixedDefense = 20.0;
    empty.morale = 80.0;
    CHECK(fightRound(empty, b) == BattleOutcome::Lost);

    Battle feral;
    feral.minutemen = 4.0;
    feral.morale = 80.0;
    feral.enemy = 10.0;
    feral.enemyMorale = 0.0;
    feral.enemyNoRout = true;
    CHECK(fightRound(feral, b) == BattleOutcome::Ongoing);

    Battle siege;
    siege.minutemen = 10.0;
    siege.morale = 90.0;
    siege.enemy = 10.0;
    siege.enemyMorale = 50.0;
    siege.plan = BattlePlan::Siege;
    fightRound(siege, b);
    CHECK(siege.enemyMorale < 50.0);

    bool backfire = false;
    CHECK(planEffect(BattlePlan::NightRaid, 0.9, backfire) < 1.0 && backfire);
}

TEST(v25_artillery_network_castle_arsenal_and_enemy_guns) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.artilleryNode = "sanctuary";
    b.artilleryRange = 50000.0;
    b.artilleryMinRange = 1000.0;
    b.arsenalHoursPerShell = 2.0;
    b.arsenalCap = 5.0;
    b.batterySelfHoursPerShell = 100.0;
    b.batteryLowShells = 1.0;
    b.batteryCap = 3.0;
    LogisticsSim sim(g, b, 202);
    sim.setOwnedSettlements({"sanctuary", "depot"});
    sim.setArtillery(true);
    sim.setArtilleryBatteries({"sanctuary", "depot"});  // sanctuary excluded as arsenal
    CHECK(sim.artilleryBatteries().size() == 1 && sim.artilleryBatteries()[0].node == "depot");
    CHECK(sim.donateCastleShell(2));
    CHECK(sim.arsenalShells() == 2 && sim.totalArtilleryShells() >= 2);
    sim.advance(4.0);  // arsenal produces + dispatches ammo run to depot
    const bool hasAmmoRun = std::any_of(sim.caravans().begin(), sim.caravans().end(),
                                        [](const Caravan& c) { return c.ammoRun; });
    CHECK(hasAmmoRun);
    sim.advance(24.0);  // delivery arrives at depot
    CHECK(sim.artilleryBatteries()[0].shells >= 1.0);
    // Enemy captures Castle: enemyCastleCovers works in range.
    InfluenceZone gz = gunnerZone("gz", {0, 0});
    gz.radius = 2000;
    sim.threat().zones().push_back(gz);
    sim.threat().rebuild();
    CHECK(sim.attackSettlement("sanctuary"));
    sim.withdrawSettlement("sanctuary");
    CHECK(sim.enemyCastleCovers({10000, 0}));
    CHECK(!sim.enemyCastleCovers({100000, 0}));
}

TEST(v25_nerve_mercy_fear_gunners_spies_synths_fog_and_save_v25) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    b.synthTeleportCooldownHours = 12.0;
    b.synthTeleportCap = 5.0;
    LogisticsSim sim(g, b, 203);
    InfluenceZone gz = gunnerZone("gz", {40000, 0});
    InfluenceZone mz = raiderZone();
    mz.id = "mz";
    mz.faction = "machines";
    mz.center = {200000, 0};
    sim.threat().zones() = {gz, mz};
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary", "depot"});
    sim.returnTroops(30.0);

    // Mercy / Fear
    const double startMercy = sim.mercy();
    sim.recordCaptiveKilled("gunners", 2);
    CHECK(sim.mercy() < startMercy);
    sim.recordNerveRoute("raiders");
    CHECK(sim.fearOf("raiders") > 0.0);

    // Spy targets exclude machines
    sim.learnSector(sim.findZone("gz"), KnowledgeLevel::Heard, "Heard from a trader");
    sim.learnSector(sim.findZone("mz"), KnowledgeLevel::Heard, "Heard from a trader");
    const auto targets = sim.spyTargets();
    CHECK(std::find(targets.begin(), targets.end(), "gz") != targets.end());
    CHECK(std::find(targets.begin(), targets.end(), "mz") == targets.end());

    // Synth limits & counter
    sim.setSynthProduction(true);
    sim.advance(48.0);
    CHECK(sim.maxOrderSynths() <= b.synthTeleportCap);

    // Fog-of-war & disguised sites
    Site mask;
    mask.id = "east_prep";
    mask.name = "East Boston Prep";
    mask.pos = {150000, 150000};
    mask.owner = "raiders";
    mask.native = "raiders";
    mask.disguised = true;
    mask.coverName = "Traders Welcome";
    mask.coverFaction = "";
    sim.sites() = {mask};
    CHECK(!sim.isSiteKnown(0));
    sim.revealSite("east_prep");
    CHECK(sim.isSiteKnown(0));
    CHECK(sim.isSiteDisguised(0));
    CHECK(sim.siteDisplayName(0) == "Traders Welcome");
    sim.revealDisguisedSite("east_prep");
    CHECK(!sim.isSiteDisguised(0));
    CHECK(sim.siteDisplayName(0) == "East Boston Prep");

    // v25 save/load round-trip
    ByteWriter w;
    sim.save(w);
    RoadGraph g2 = makeGraph();
    LogisticsSim back(g2, b, 204);
    back.threat().zones() = {gz, mz};
    back.sites() = {mask};
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(std::abs(back.mercy() - sim.mercy()) < 1e-9);
    CHECK(std::abs(back.fearOf("raiders") - sim.fearOf("raiders")) < 1e-9);
    CHECK(back.isSiteKnown(0) && !back.isSiteDisguised(0));
}

// The word of an attack comes at once only if someone of ours sees them set out; else
// unseenWarningHours before they arrive (saved while it waits).
TEST(attack_word_needs_eyes) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.unseenWarningHours = 0.5;
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    sim.lairCleared("lair");
    sim.drainEvents();
    CHECK(sim.lairRespawned("lair"));  // no post, no foothold, no scouting
    auto attacked = [](const std::vector<SimEvent>& ev) {
        for (const auto& e : ev)
            if (e.type == EventType::ZoneAttacked) return &e - ev.data();
        return std::ptrdiff_t{-1};
    };
    CHECK(attacked(sim.drainEvents()) < 0);
    CHECK(sim.threat().zones()[0].underAttack);
    sim.advance(b.zoneHoldHours - 1.0);
    CHECK(attacked(sim.drainEvents()) < 0);
    // Saved while the word waits: it still comes, once.
    ByteWriter w;
    sim.save(w);
    LogisticsSim back(g, b);
    back.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    back.advance(0.75);
    const auto ev = back.drainEvents();
    const auto at = attacked(ev);
    CHECK(at >= 0);
    if (at >= 0) {
        CHECK(ev[at].flag);  // told late
        CHECK(ev[at].holdHours <= b.unseenWarningHours + 1e-6);
    }
    back.advance(0.1);
    CHECK(attacked(back.drainEvents()) < 0);

    // A post by the target sees them: the word at once, with the post's extra time.
    LogisticsSim seen(g, b);
    seen.threat().zones().push_back(raiderZone());
    seen.returnTroops(5.0);
    seen.lairCleared("lair");
    CHECK(seen.addCheckpoint("bridge", 1.0, 2.0).has_value());
    seen.drainEvents();
    CHECK(seen.lairRespawned("lair"));
    const auto ev2 = seen.drainEvents();
    const auto at2 = attacked(ev2);
    CHECK(at2 >= 0 && !ev2[at2].flag);
    if (at2 >= 0) CHECK_NEAR(ev2[at2].holdHours, b.zoneHoldHours + b.checkpointWarningHours, 1e-9);
}

// Agents: only the organized armies have spies among us; the leader found is marked,
// not killed; his death weakens his sector.
TEST(agents_from_the_castle_and_leaders) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.spyHome = "sanctuary";
    b.spyBase[4] = 1.0;  // the leader is always found here
    b.spyPerRank = 0.0;
    LogisticsSim sim(g, b, 5);
    sim.threat().zones().push_back(gunnerZone("gunners_here", {40000, 0}));
    sim.threat().rebuild();
    sim.advance(1.0);
    CHECK(!b.doctrine("raiders").spies && !b.doctrine("supermutants").spies);
    CHECK(b.doctrine("gunners").spies && b.doctrine("institute").spies);
    // The Brotherhood keeps no spies among us: it watches from its vertibirds.
    CHECK(!b.doctrine("brotherhood").spies && b.doctrine("brotherhood").aerialRecon);
    CHECK(b.doctrine("gunners").stores && !b.doctrine("institute").stores);
    // No agent among those he cannot pass for: super mutants eat people; synths, creatures.
    CHECK(b.doctrine("raiders").passable && b.doctrine("gunners").passable);
    CHECK(!b.doctrine("supermutants").passable && !b.doctrine("synths").passable && !b.doctrine("ghouls").passable);
    sim.setOwnedSettlements({"sanctuary"});
    CHECK(sim.spyMissionFits(SpyMission::Sabotage, 0));  // Gunners keep stores
    InfluenceZone mutants = gunnerZone("mutants_here", {80000, -20000});
    mutants.faction = "supermutants";
    sim.threat().zones().push_back(mutants);
    sim.threat().rebuild();
    CHECK(!sim.spyMissionFits(SpyMission::Recon, 1) && sim.sendSpy(SpyMission::Recon, 1) == 0);
    const double before = sim.threat().zones()[0].modifier;
    CHECK(sim.sendSpy(SpyMission::FindLeader, 0) != 0);
    bool found = false;
    for (int h = 0; h < 48; ++h) {
        sim.advance(1.0);
        for (const auto& e : sim.drainEvents()) found |= e.type == EventType::LeaderFound && e.zone == 0;
    }
    CHECK(found);
    CHECK_NEAR(sim.threat().zones()[0].modifier, before, 1e-12);  // found, not dead
    CHECK(sim.leaderKilled(0));
    CHECK_NEAR(sim.threat().zones()[0].modifier, before * 0.75, 1e-12);

    // The home lost: agents out are called back, none can be sent.
    CHECK(sim.sendSpy(SpyMission::Recon, 0) != 0);
    sim.setOwnedSettlements({});
    CHECK(!sim.spiesAvailable() && sim.sendSpy(SpyMission::Recon, 0) == 0);
    sim.advance(1.0);
    CHECK(sim.spyJobs().empty());
}

// Our agent in a sector we attack opens the way, and comes home with his cover gone;
// killed in a fight the game showed, the named soldier is dead.
TEST(agent_inside_an_assault) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.spyHome = "sanctuary";
    LogisticsSim sim(g, b, 11);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary"});
    sim.returnTroops(30.0);
    sim.advance(1.0);
    const auto agent = sim.sendSpy(SpyMission::Recon, 0);
    CHECK(agent != 0);
    CHECK(!sim.agentIn(0));  // still on the road from the Castle
    sim.advance(sim.agentTravelHours(0) + 0.5);
    CHECK(sim.agentIn(0) != nullptr);
    const auto id = sim.orderAssault(0, 25.0, 0.0, BattlePlan::Frontal);
    CHECK(id.has_value());
    if (id && sim.battle(*id)) {
        CHECK(sim.battle(*id)->note.find("opens the way") != std::string::npos);
        CHECK(sim.battle(*id)->planFactor >= 1.1 - 1e-9);
    }
    for (int h = 0; h < 40 && id && sim.battle(*id) && sim.battle(*id)->outcome == BattleOutcome::Ongoing; ++h) sim.advance(1.0);
    CHECK(sim.spyJobs().empty());  // home (or caught), the cover gone
    const std::string name = sim.soldier(agent)->name;
    if (sim.soldier(agent)->status == 0) {
        CHECK(sim.agentFell(name));
        CHECK(sim.soldier(agent)->status == 1);
    }
    CHECK(!sim.agentFell("Nobody Here"));
}

// The agent who found their leader stays there. In a feint at his sector he makes it look
// real from inside (more of them drawn, the trick learnt slower) and tells us what they
// did; told to stay hidden, he keeps his cover through a real attack; the leader dead, he
// comes home.
TEST(agent_sells_a_feint_and_may_stay_hidden) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.spyHome = "sanctuary";
    b.spyBase[4] = 1.0;  // the leader is always found
    b.spyPerRank = 0.0;
    auto zonesFor = [] {
        InfluenceZone gz = gunnerZone("c_gunners", {60000, 0});
        gz.strength = 3.0;
        InfluenceZone other = gunnerZone("north_gunners", {40000, 30000});
        other.strength = 3.0;
        return std::vector<InfluenceZone>{gz, other};
    };
    auto setup = [&](LogisticsSim& sim) {
        sim.threat().zones() = zonesFor();
        sim.updateZoneActivity();
        sim.threat().rebuild();
        sim.setOwnedSettlements({"sanctuary"});
        sim.returnTroops(60.0);
        sim.advance(1.0);
    };
    auto feint = [&](LogisticsSim& sim) {
        CHECK(sim.sendOrder(LogisticsSim::OrderKind::Diversion, "c_gunners", 20.0, 0.0, BattlePlan::HitAndRun, LogisticsSim::OrderIssuer::Simulation));
        sim.advance(6.0);
        return sim.diversionAgainst("gunners", 1);
    };

    LogisticsSim plain(g, b, 9);
    setup(plain);
    const double without = feint(plain);
    CHECK(without > 0.0);

    LogisticsSim inside(g, b, 9);
    setup(inside);
    const auto agent = inside.sendSpy(SpyMission::FindLeader, 0);
    CHECK(agent != 0);
    inside.advance(inside.agentTravelHours(0) + b.spyHours * 1.5 + 1.0);
    CHECK(inside.spyJobs().size() == 1 && inside.spyJobs()[0].staying);  // he stays with the leader
    CHECK(inside.agentIn(0) && !inside.agentIn(1));
    CHECK(inside.soldier(agent)->posting != 0);
    inside.advance(48.0);
    CHECK(inside.agentIn(0));  // no due time while he stays
    inside.drainEvents();
    CHECK(feint(inside) > without);  // he sold it
    bool told = false;
    for (const auto& e : inside.drainEvents())
        told |= e.type == EventType::SpyReport && e.flag && e.note.find("they think it was real") != std::string::npos;
    CHECK(told);
    CHECK(inside.agentIn(0));  // a feint costs him nothing

    // Strike / Stay hidden; kept by a save.
    CHECK(!inside.setSpyHidden(5, true));
    CHECK(inside.setSpyHidden(0, true));
    ByteWriter w;
    inside.save(w);
    LogisticsSim back(g, b);
    back.threat().zones() = zonesFor();
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.spyJobs().size() == 1 && back.spyJobs()[0].staying && back.spyJobs()[0].hidden);

    // Hidden through a real attack: no help, no cover lost.
    inside.advance(b.diversionHours);
    const auto id = inside.orderAssault(0, 25.0, 0.0, BattlePlan::Frontal);
    CHECK(id.has_value());
    if (id && inside.battle(*id)) CHECK(inside.battle(*id)->note.find("stays hidden") != std::string::npos);
    bool coverGone = false;
    for (int h = 0; h < 40 && id && inside.battle(*id) && inside.battle(*id)->outcome == BattleOutcome::Ongoing; ++h) {
        inside.advance(1.0);
        for (const auto& e : inside.drainEvents())
            coverGone |= e.type == EventType::SpyCaught || e.note.find("the cover gone") != std::string::npos;
    }
    CHECK(!coverGone);
    if (!inside.threat().zones()[0].playerHeld) {
        CHECK(inside.agentIn(0));
        // The leader dead: he comes home.
        CHECK(inside.leaderKilled(0));
        CHECK(inside.spyJobs().empty() && inside.soldier(agent)->posting == 0);
    } else {
        inside.advance(1.0);
        CHECK(inside.spyJobs().empty());  // the sector ours: nothing left to stay for
    }
}

// Named soldiers by choice: the ones picked go with the next order (marching with the army
// and leading its battle), an agent is chosen by name, a garrison commander leads his
// sector's defense, relief has an officer, every soldier keeps a record (its length the
// player's choice), all of it kept by a save; posts whose reason is gone are given up.
TEST(named_soldiers_by_choice) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.riskAversion = 0.0;
    b.ambushPerHour = {0, 0, 0, 0, 0, 0};
    b.spyHome = "sanctuary";
    LogisticsSim sim(g, b, 21);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary"});
    sim.returnTroops(80.0);
    sim.advance(1.0);
    const auto cpl = sim.enlist(Rank::Corporal);
    const auto lt = sim.enlist(Rank::Lieutenant);
    const auto sgt = sim.enlist(Rank::Sergeant);
    CHECK(!sim.soldier(cpl)->record.empty() &&
          sim.soldier(cpl)->record.back().text.find("enlisted as Cpl.") != std::string::npos &&
          sim.soldier(cpl)->record.back().text.find("Cpl..") == std::string::npos);

    // Picked for the next order: they march with it and lead its battle.
    CHECK(sim.toggleOrderPick(cpl) && sim.toggleOrderPick(lt));
    CHECK(!sim.toggleOrderPick(lt) && sim.toggleOrderPick(lt));  // off, on again
    sim.usePickedOfficers();
    CHECK(sim.orderPicks().empty());
    using K = LogisticsSim::OrderKind;
    sim.learnSector(sim.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto march = sim.startMarch(K::Assault, "bridge_raiders", 30.0, 0.0, BattlePlan::Frontal);
    sim.clearPendingOfficers();
    CHECK(march && *march > 0);
    CHECK(sim.soldier(cpl)->duty == Duty::March && sim.soldier(lt)->duty == Duty::March);
    CHECK(!soldierFree(*sim.soldier(lt)) && soldierFree(*sim.soldier(sgt)));
    std::uint32_t battle = 0;
    for (int h = 0; h < 30 && battle == 0; ++h) {
        sim.advance(1.0);
        for (const auto& e : sim.drainEvents())
            if (e.type == EventType::MarchArrived) battle = e.battle;
    }
    CHECK(battle > 0);
    const auto in = sim.soldiersIn(battle);
    CHECK(in.size() == 2 && std::find(in.begin(), in.end(), cpl) != in.end() &&
          std::find(in.begin(), in.end(), lt) != in.end());
    CHECK(std::find(in.begin(), in.end(), sgt) == in.end());  // not picked: stays
    for (int h = 0; h < 48 && sim.battle(battle) && sim.battle(battle)->outcome == BattleOutcome::Ongoing; ++h)
        sim.advance(1.0);
    const Soldier* vet = sim.soldier(lt);
    CHECK(vet->battles == 1 && vet->duty == Duty::None);
    bool fought = false;
    for (const auto& n : vet->record)
        fought |= n.text.find(" at ") != std::string::npos && n.text.rfind("Day ", 0) == 0 &&
                  (n.text.find("won") != std::string::npos || n.text.find("lost") != std::string::npos ||
                   n.text.find("fell") != std::string::npos);
    CHECK(fought);

    // An agent chosen by name; one busy cannot go.
    const auto agent = sim.enlist(Rank::Private);
    InfluenceZone gunners = gunnerZone("spy_gunners", {80000, 30000});
    sim.threat().zones().push_back(gunners);
    sim.threat().rebuild();
    CHECK(sim.sendSpy(SpyMission::Recon, 1, "", agent) == agent);
    CHECK(sim.sendSpy(SpyMission::Recon, 1, "", agent) == 0);

    // A garrison commander leads his sector's defense; the sector lost, he is free again.
    LogisticsSim war(g, b, 22);
    war.threat().zones().push_back(raiderZone());
    war.threat().rebuild();
    war.returnTroops(40.0);
    CHECK(war.lairCleared("lair"));
    CHECK_NEAR(war.assignGarrison(0, 20.0), 20.0, 1e-9);
    const auto cmd = war.enlist(Rank::Captain);
    CHECK(war.appoint(cmd, Duty::Garrison, "nowhere").size() > 0);
    CHECK(war.appoint(cmd, Duty::Garrison, "bridge_raiders").empty());
    CHECK(war.onDuty(Duty::Garrison, "bridge_raiders") && war.onDuty(Duty::Garrison, "bridge_raiders")->id == cmd);
    const auto other = war.enlist(Rank::Sergeant);
    CHECK(war.appoint(other, Duty::Garrison, "bridge_raiders").empty());  // takes over
    CHECK(war.soldier(cmd)->duty == Duty::None && war.soldier(other)->duty == Duty::Garrison);
    CHECK(war.appoint(cmd, Duty::Garrison, "bridge_raiders").empty());
    CHECK(war.lairRespawned("lair"));
    std::uint32_t defense = 0;
    for (int h = 0; h < 24 && defense == 0; ++h) {
        war.advance(1.0);
        for (const auto& bt : war.battles())
            if (bt.kind == BattleKind::ZoneDefense && bt.zone == 0) defense = bt.id;
    }
    CHECK(defense > 0);
    const auto def = war.soldiersIn(defense);
    CHECK(std::find(def.begin(), def.end(), cmd) != def.end());
    if (war.soldier(cmd)->status == 0 && war.relieve(cmd)) CHECK(war.soldier(cmd)->duty == Duty::None);
    CHECK(!war.relieve(cmd));

    // Relief with an officer.
    LogisticsSim help(g, b, 23);
    help.threat().zones().push_back(raiderZone());
    help.threat().rebuild();
    help.setOwnedSettlements({"sanctuary", "depot"});
    help.returnTroops(30.0);
    const auto officer = help.enlist(Rank::Lieutenant);
    const bool attacked = help.attackSettlement("depot");
    CHECK(attacked);
    if (attacked) {
        const auto rid = help.sendRelief(1, "depot", 8.0, -1, officer);
        CHECK(rid != 0 && help.soldier(officer)->duty == Duty::Relief);
        CHECK(help.sendRelief(1, "depot", 2.0, -1, officer) == 0);  // he is already leading one
        for (int h = 0; h < 48 && help.soldier(officer)->duty == Duty::Relief; ++h) help.advance(1.0);
        CHECK(help.soldier(officer)->duty == Duty::None);
    }

    // Records: their length is the player's; a save keeps posts, records and picks.
    sim.setHistoryLength(0);
    for (int i = 0; i < 20; ++i) sim.setHistoryLength(0);
    const auto rookie = sim.enlist(Rank::Private);
    CHECK(sim.appoint(sgt, Duty::Front).empty());
    CHECK(sim.toggleOrderPick(rookie));
    CHECK(sim.historyCap() == 8);
    sim.setHistoryLength(2);
    CHECK(sim.historyCap() > 32);
    ByteWriter w;
    sim.save(w);
    LogisticsSim back(g, b);
    back.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.historyLength() == 2 && back.frontCommander() && back.frontCommander()->id == sgt);
    CHECK(back.orderPicks().size() == 1 && back.orderPicks()[0] == rookie);
    CHECK(back.soldier(lt) && back.soldier(lt)->battles == vet->battles &&
          back.soldier(lt)->record.size() == sim.soldier(lt)->record.size());
    back.setHistoryLength(0);
    for (const auto& s : back.roster()) CHECK(s.record.size() <= 8);
}

// Armies in the field on the War Map: ours on the march holds the ground round it (its size
// by its men) and a supply line back home, cut where their people stand (and then it
// fights short of supply); beaten or done, the men walk home, their ground going with
// them; theirs coming at us do the same in their colour.
TEST(armies_hold_ground_on_the_war_map) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.riskAversion = 0.0;
    b.ambushPerHour = {0, 0, 0, 0, 0, 0};
    {
        LogisticsSim tmp(g, b);
        CHECK_NEAR(tmp.armyReach(1.0), b.armyReachMin, 1e-9);
        CHECK_NEAR(tmp.armyReach(1000.0), b.armyReachMax, 1e-9);
        CHECK(tmp.armyReach(20.0) > tmp.armyReach(9.0));
    }

    // Ours on the march, with a raider camp's people standing by the road at Junction A.
    LogisticsSim sim(g, b, 41);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    Site camp;
    camp.id = "roadside_camp";
    camp.name = "Roadside Camp";
    camp.pos = {20000, 3000};
    camp.native = "raiders";
    camp.people = {{20000, 0}, {20500, 300}};
    sim.sites() = {camp};
    sim.setOwnedSettlements({"sanctuary"});
    sim.returnTroops(40.0);
    sim.markProvincesStale();
    sim.ensureProvinces();
    using K = LogisticsSim::OrderKind;
    sim.learnSector(sim.findZone("bridge_raiders"), KnowledgeLevel::Found, "Scouted");
    const auto march = sim.startMarch(K::Assault, "bridge_raiders", 20.0, 0.0, BattlePlan::Frontal);
    CHECK(march && *march > 0);
    sim.advance(1.0);
    bool found = false;
    for (const auto& a : sim.mapArmies()) {
        if (a.caravan != *march) continue;
        found = true;
        CHECK(a.owner == 0 && !a.home && a.men > 15.0 && !a.trail.empty());
        CHECK_NEAR(a.trail.front().x, 0.0, 1e-6);
        const int cell = sim.provinceAt(a.pos);
        CHECK(cell >= 0 && sim.provinces()[static_cast<std::size_t>(cell)] == 0);  // its ground is ours
    }
    CHECK(found);
    bool cutSeen = false, gapSeen = false;
    std::uint32_t battle = 0;
    for (int h = 0; h < 30 && battle == 0; ++h) {
        sim.advance(1.0);
        if (sim.caravan(*march) && sim.marchCut(*march)) {
            cutSeen = true;
            const int at = sim.provinceAt({20000, 0});
            gapSeen |= at >= 0 && sim.provinces()[static_cast<std::size_t>(at)] != 0;  // the line has a gap there
        }
        for (const auto& e : sim.drainEvents())
            if (e.type == EventType::MarchArrived) battle = e.battle;
    }
    CHECK(cutSeen);
    CHECK(gapSeen);
    CHECK(battle > 0);

    // A raid walks home whatever came of it; the men reach the reserve when they get there.
    LogisticsSim raid(g, b, 42);
    raid.threat().zones().push_back(raiderZone());
    raid.threat().rebuild();
    raid.setOwnedSettlements({"sanctuary"});
    raid.returnTroops(30.0);
    const auto id = raid.orderRaid(0, 12.0, 0.0, BattlePlan::HitAndRun);
    CHECK(id.has_value());
    for (int h = 0; h < 30 && id && raid.battle(*id) && raid.battle(*id)->outcome == BattleOutcome::Ongoing; ++h)
        raid.advance(1.0);
    CHECK(raid.retreats().size() == 1 && raid.retreats()[0].owner == 0);
    bool goingHome = false;
    for (const auto& a : raid.mapArmies()) goingHome |= a.home && a.owner == 0;
    CHECK(goingHome);
    const double before = raid.manpower();
    ByteWriter w;
    raid.save(w);
    LogisticsSim back(g, b);
    back.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd() && back.retreats().size() == 1);
    raid.advance(12.0);
    CHECK(raid.retreats().empty() && raid.manpower() > before);

    // Theirs coming at a sector of ours (a post there sees them), along the road from
    // their nearest sector, in their colour.
    LogisticsSim war(g, b, 43);
    InfluenceZone far = raiderZone();
    far.id = "far_raiders";
    far.center = {80000, -30000};
    war.threat().zones() = {raiderZone(), far};
    war.threat().rebuild();
    war.returnTroops(20.0);
    CHECK(war.lairCleared("lair"));
    war.assignGarrison(0, 4.0);
    CHECK(war.addCheckpoint("bridge", 1.0, 2.0).has_value());
    war.drainEvents();
    CHECK(war.lairRespawned("lair"));
    war.advance(0.5);
    Vec2 first{}, later{};
    bool seen1 = false, seen2 = false;
    for (const auto& a : war.mapArmies())
        if (a.owner == 2 && !a.home) {
            first = a.pos;
            seen1 = true;
        }
    war.advance(b.zoneHoldHours * 0.5);
    for (const auto& a : war.mapArmies())
        if (a.owner == 2 && !a.home) {
            later = a.pos;
            seen2 = true;
        }
    CHECK(seen1 && seen2);
    const Vec2 target = war.threat().zones()[0].center;
    CHECK(distance(later, target) < distance(first, target));
}

// Doctrine on defense (2026-11-22): when we attack, they defend by their doctrine (Gunners
// dig in, wait for us, give ground; a rabble scatters; mutants come out); dug in they hold
// on longer and are harder; an ambush only if they knew we were coming. When they attack
// us, our commander picks how we defend and we can change it. Relief comes by the hours
// a battle has gone on, 3D hours too, from as far as their doctrine reaches.
TEST(doctrine_on_defense_both_sides) {
    using DP = DefensePlan;
    // the tables
    CHECK(defensePlanEdge(DP::Hold, BattlePlan::Frontal, 1) > 1.0);
    CHECK(defensePlanEdge(DP::Hold, BattlePlan::Siege, 1) < 1.0);
    CHECK(defensePlanEdge(DP::Ambush, BattlePlan::Frontal, 1) > defensePlanEdge(DP::Ambush, BattlePlan::Frontal, 2));
    CHECK(defensePlanEdge(DP::FallBack, BattlePlan::Frontal, 1) < 1.0 && defensePlanEdge(DP::FallBack, BattlePlan::Frontal, 3) > 1.0);
    CHECK(defenseRoutMult(DP::Hold) < 1.0 && defenseRoutMult(DP::Scatter) > 1.0);
    CHECK(ourDefenseEdge(DP::Ambush, EnemyPlan::Assault, 1, false) == 1.0);  // no warning: nobody to wait for
    CHECK(ourDefenseEdge(DP::Ambush, EnemyPlan::Assault, 1, true) > 1.0);

    // what each side picks
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    int seen[6] = {0, 0, 0, 0, 0, 0};
    bool ambushWithoutWord = false;
    for (std::uint64_t seed = 1; seed <= 60; ++seed) {
        LogisticsSim s(g, b, seed);
        s.threat().zones().push_back(gunnerZone("gz", {40000, 0}));
        s.returnTroops(40.0);
        const auto id = s.orderAssault(0, 25, 0, BattlePlan::Frontal);
        if (!id || !s.battle(*id)) continue;
        const Battle* bt = s.battle(*id);
        ++seen[std::min<int>(bt->enemyPlan, 5)];
        // an ambush only when their spies told them we were coming
        if (bt->enemyPlan == static_cast<std::uint8_t>(DP::Ambush) && bt->note.find("knew we were coming") == std::string::npos)
            ambushWithoutWord = true;
    }
    CHECK(seen[static_cast<int>(DP::Hold)] > 0 && seen[static_cast<int>(DP::FallBack)] > 0);
    CHECK(!ambushWithoutWord);
    CHECK(seen[static_cast<int>(DP::Scatter)] == 0);  // mercenaries do not scatter

    // our defense: a garrison commander warned of the attack lays an ambush; we can change it
    LogisticsSim war(g, b, 7);
    war.threat().zones().push_back(raiderZone());
    war.threat().rebuild();
    war.returnTroops(40.0);
    CHECK(war.lairCleared("lair"));
    war.assignGarrison(0, 20.0);
    CHECK(war.addCheckpoint("bridge", 1.0, 2.0).has_value());  // a post sees them: we know
    const auto cmd = war.enlist(Rank::Sergeant);
    CHECK(war.appoint(cmd, Duty::Garrison, "bridge_raiders").empty());
    CHECK(war.lairRespawned("lair"));
    std::uint32_t defense = 0;
    for (int h = 0; h < 24 && defense == 0; ++h) {
        war.advance(1.0);
        for (const auto& bt : war.battles())
            if (bt.kind == BattleKind::ZoneDefense && bt.outcome == BattleOutcome::Ongoing) defense = bt.id;
    }
    CHECK(defense > 0);
    if (defense > 0 && war.battle(defense)) {
        const Battle* bt = war.battle(defense);
        if (bt->enemyKnown) CHECK(bt->ourDefense == static_cast<std::uint8_t>(DP::Ambush));
        CHECK(war.setOurDefense(defense, static_cast<int>(DP::Hold)));
        CHECK(war.battle(defense)->ourDefense == static_cast<std::uint8_t>(DP::Hold));
        CHECK(!war.setOurDefense(defense, 9));
    }

    // relief by hours, 3D too; Gunners reach further (radio)
    CHECK(b.doctrine("gunners").reliefRangeMult > 1.0 && b.doctrine("raiders").reliefRangeMult == 1.0);
    Balance rb = quietBalance();
    rb.reliefSpeed = 1e9;
    for (auto& d : rb.doctrines)
        if (d.faction == "gunners") {
            d.relief = 1000.0;  // they always send it when they can
            d.defense = {1.0, 0.0, 0.0, 0.0, 0.0, 0.0};
        }
    LogisticsSim far(g, rb, 8);
    far.threat().zones().push_back(gunnerZone("g1", {40000, 0}));
    far.threat().zones().push_back(gunnerZone("g2", {40000, 55000}));  // 55000 away: past 40000, inside 60000
    far.threat().rebuild();
    far.returnTroops(60.0);
    const auto aid = far.orderAssault(0, 40, 0, BattlePlan::Siege);
    CHECK(aid.has_value());
    if (aid && far.battle(*aid)) {
        const double startEnemy = far.battle(*aid)->startEnemy;
        CHECK(far.takeBattle3D(*aid));            // the player fights it in 3D meanwhile
        far.advance(rb.reliefAfterRounds + 1.5);
        const Battle* bt = far.battle(*aid);
        CHECK(bt != nullptr);
        if (bt) {
            CHECK(bt->round == 0 && bt->hours >= rb.reliefAfterRounds);  // no rounds in 3D, the hours go on
            CHECK(bt->startEnemy > startEnemy + 0.5 || far.reliefOnWay(*aid) > 0.0);  // relief came from 55000 away
        }
    }
}

// Two sectors of an army cleared in the same look (2026-12-11: HalluciGen's survivors went to
// Greenetech, cleared at the same moment, then on to Mass Bay): they go straight to a sector
// the army still holds.
TEST(survivors_never_regroup_at_a_sector_cleared_with_theirs) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b, 72);
    InfluenceZone hallu = gunnerZone("hallu", {40000, 0});
    InfluenceZone green = gunnerZone("green", {40000, 20000});
    InfluenceZone massbay = gunnerZone("massbay", {40000, 70000});
    hallu.location = "Fallout4.esm|0x00000A01";
    green.location = "Fallout4.esm|0x00000A02";
    massbay.location = "Fallout4.esm|0x00000A03";
    sim.threat().zones() = {hallu, green, massbay};
    sim.threat().rebuild();
    sim.updateZoneActivity();
    for (const auto& z : sim.threat().zones()) CHECK(z.activity > 0.0);
    sim.drainEvents();
    const auto emptied = sim.zonesEmptied({0, 1});
    CHECK(emptied.size() == 2);
    CHECK(sim.threat().zones()[0].vacant && sim.threat().zones()[1].vacant);
    CHECK(sim.regroups().size() == 2);
    for (const auto& rg : sim.regroups()) CHECK(rg.at == 2);  // both to Mass Bay, none to the other
    for (const auto& e : sim.drainEvents())
        if (e.type == EventType::EnemyRegroup) CHECK(e.zone == 2);
}

// Survivors of a sector an army lost gather in its nearest sector to plan (2026-11-22:
// Gunners Plaza falls, its men go to Quincy for a while): that sector is stronger, they
// walk there on the War Map, the lost sector (ours now) is counterattacked more often and
// the gathered men go in; nothing done in time, they drift away.
TEST(survivors_regroup_to_plan_a_counterattack) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b, 71);
    sim.threat().zones().push_back(gunnerZone("plaza", {40000, 0}));
    sim.threat().zones().push_back(gunnerZone("quincy", {40000, 40000}));
    sim.threat().rebuild();
    sim.threat().zones()[0].playerHeld = true;  // we took the Plaza
    const double before = sim.threat().zones()[1].modifier;
    sim.drainEvents();
    sim.regroupFrom(0, 2.0);
    CHECK(sim.regroups().size() == 1 && sim.regroups()[0].at == 1);
    CHECK(sim.threat().zones()[1].modifier > before);
    bool told = false;
    for (const auto& e : sim.drainEvents()) told |= e.type == EventType::EnemyRegroup && e.zone == 1;
    CHECK(told);
    CHECK(!sim.retreats().empty() && sim.retreats().back().owner == 2);  // they walk to Quincy
    CHECK(sim.regroupAttackFactor(0) > 1.0 && sim.regroupAttackFactor(1) == 1.0);
    // the counterattack goes in with them
    CHECK(sim.useRegroup(0) > 1.0);
    CHECK(sim.regroups().empty());
    CHECK_NEAR(sim.threat().zones()[1].modifier, before, 1e-9);
    // nothing done in time: they drift away
    sim.regroupFrom(0, 2.0);
    sim.advance(b.regroupDays * 24.0 + 1.0);
    CHECK(sim.regroups().empty());
    CHECK_NEAR(sim.threat().zones()[1].modifier, before, 1e-6);
    // saved while they gather
    sim.regroupFrom(0, 2.0);
    ByteWriter w;
    sim.save(w);
    LogisticsSim back(g, b);
    back.threat().zones().push_back(gunnerZone("plaza", {40000, 0}));
    back.threat().zones().push_back(gunnerZone("quincy", {40000, 40000}));
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.regroups().size() == 1 && back.regroups()[0].lost == 0 && back.regroups()[0].at == 1);
    // a rabble does not regroup when the player clears it (doctrine retreatShare 0)
    CHECK(b.doctrine("raiders").retreatShare <= 0.0 && b.doctrine("gunners").retreatShare > 0.0);
}

// Map rules from the 2026-11-22 play test: a friendly people's home in a sector we take
// stays theirs; of the places one leader shares (the USS Constitution before and after its
// voyage) only the one he is at holds ground; the ground between a place's people near it
// is theirs too (one area, no holes).
TEST(map_rules_friendly_homes_leaders_and_filled_ground) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    // a friendly home inside a sector we take
    LogisticsSim sim(g, b, 61);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    Site ship;
    ship.id = "ship";
    ship.name = "Ship";
    ship.pos = {44000, 3000};  // inside the raiders' sector (centre 40000, 0; 15000 round)
    ship.native = "ironsides";
    sim.sites() = {ship};
    sim.returnTroops(10.0);
    CHECK(sim.lairCleared("lair"));
    CHECK(sim.threat().zones()[0].playerHeld);
    sim.markProvincesStale();
    sim.ensureProvinces();
    const auto shipCell = static_cast<std::size_t>(sim.provinceAt(ship.pos));
    CHECK(sim.provinces()[shipCell] >= LogisticsSim::kNativeBase);  // theirs, not ours
    const auto open = static_cast<std::size_t>(sim.provinceAt({34000, -4000}));
    CHECK(sim.provinces()[open] == 0);  // the rest of the sector is ours

    // one leader, two places: only where he is holds ground
    LogisticsSim two(g, b, 62);
    Site harbour = ship;
    harbour.id = "harbour";
    harbour.pos = {60000, 20000};
    harbour.boss = {0x123};
    Site roof = harbour;
    roof.id = "roof";
    roof.pos = {20000, -20000};
    two.sites() = {harbour, roof};
    two.markProvincesStale();
    two.ensureProvinces();
    const auto atHarbour = static_cast<std::size_t>(two.provinceAt(harbour.pos));
    const auto atRoof = static_cast<std::size_t>(two.provinceAt(roof.pos));
    CHECK(two.provinces()[atHarbour] >= LogisticsSim::kNativeBase && two.provinces()[atRoof] >= LogisticsSim::kNativeBase);
    CHECK(two.sharedBosses().size() == 1 && two.sharedBosses()[0] == 0x123);
    two.setBossAt(0x123, {60200, 19800});
    two.ensureProvinces();
    CHECK(!two.siteAway(0) && two.siteAway(1));
    CHECK(two.provinces()[atHarbour] >= LogisticsSim::kNativeBase && two.provinces()[atRoof] < LogisticsSim::kNativeBase);
    two.setBossAt(0x123, {20100, -20100});  // the ship moved
    two.ensureProvinces();
    CHECK(two.siteAway(0) && !two.siteAway(1));
    ByteWriter w;
    two.save(w);
    LogisticsSim back(g, b);
    back.sites() = {harbour, roof};
    ByteReader r(w.data());
    CHECK(back.load(r) && r.atEnd());
    CHECK(back.siteAway(0) && !back.siteAway(1) && back.sites()[0].away);

    // filled ground between a place's people
    Balance wide = b;
    wide.townHullReach = 6000.0;
    LogisticsSim town(g, wide, 63);
    Site dc = ship;
    dc.id = "town";
    dc.native = "diamondcity";
    dc.pos = {60000, 20000};
    dc.people = {{64000, 20000}, {60000, 24000}, {64000, 24000}};
    town.sites() = {dc};
    town.markProvincesStale();
    town.ensureProvinces();
    const auto between = static_cast<std::size_t>(town.provinceAt({62200, 22200}));  // over 2000 from the place and each of them
    CHECK(town.provinces()[between] >= LogisticsSim::kNativeBase);
}

// Where our agent waits for the player: out of their people's ground, on the player's side.
TEST(agent_waits_clear_of_their_people) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(gunnerZone("c_gunners", {60000, 0}));
    Site camp;
    camp.id = "camp";
    camp.name = "Camp";
    camp.pos = {60000, 0};
    camp.native = "gunners";
    camp.people = {{57000, 0}, {56000, 300}};  // they stand out toward the road
    Site other = camp;
    other.id = "raider_camp";
    other.native = "raiders";  // not theirs: no say in it
    other.pos = {53000, 0};
    other.people = {{53000, 0}};
    sim.sites() = {camp, other};
    const Vec2 heart{60000, 0}, player{50000, 0};
    const Vec2 at = sim.agentWaitPoint(0, heart, player, 2500.0, 9000.0);
    CHECK(at.x < heart.x && std::abs(at.y) < 1e-6);  // toward the player
    for (const auto& p : camp.people) CHECK(distance(at, p) >= b.peopleReach);
    CHECK(distance(at, heart) >= 2500.0 && distance(at, heart) <= 9000.0);
    CHECK_NEAR(distance(at, heart), 6000.0, 1e-6);  // just past them (the first clear step), not as far as it may go
    // Nobody outdoors: at the least distance.
    sim.sites()[0].people.clear();
    CHECK_NEAR(distance(sim.agentWaitPoint(0, heart, player, 2500.0, 9000.0), heart), 2500.0, 1e-6);
    // Never past maxOut.
    sim.sites()[0].people = {{55000, 0}, {53500, 0}, {52000, 0}};
    CHECK(distance(sim.agentWaitPoint(0, heart, player, 2500.0, 6000.0), heart) <= 6000.0 + 1e-6);
}

// One side: the Institute's synths in the field are the Institute ("synths" in older data
// reads as "institute").
TEST(synths_are_the_institute) {
    std::vector<InfluenceZone> zones;
    ConfigReport report;
    CHECK(loadZones(R"({"zones": [{"id": "hagen", "faction": "synths", "center": [0, 0], "radius": 5000, "strength": 4}]})",
                    zones, report));
    CHECK(zones.size() == 1 && zones[0].faction == "institute");
    std::vector<Site> sites;
    CHECK(loadSites(R"({"sites": [{"id": "arcjet", "name": "ArcJet", "pos": [0, 0], "native": "synths"}]})", sites, report));
    CHECK(sites.size() == 1 && sites[0].native == "institute");

    // An older save with an enemy post of "synths": it loads as the Institute's.
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b);
    sim.threat().zones().push_back(raiderZone());
    CHECK(sim.addEnemyPost("c", "synths").has_value());
    ByteWriter w;
    sim.save(w);
    LogisticsSim back(g, b);
    back.threat().zones().push_back(raiderZone());
    ByteReader r(w.data());
    CHECK(back.load(r));
    CHECK(!back.threat().enemyPosts().empty() && back.threat().enemyPosts()[0].faction == "institute");
}

// names.json keeps men's and women's first names apart; a soldier's sex follows his or
// her first name (the agent in disguise takes an enemy of the same sex). An old single
// "first" list still loads.
TEST(names_by_sex) {
    Balance b;
    ConfigReport report;
    CHECK(loadNames(R"({"male": ["Walter"], "female": ["Rosa"], "last": ["Nash"]})", b, report));
    CHECK(b.firstNames.size() == 2 && b.femaleNames.size() == 1);
    CHECK(b.nameIsFemale("Rosa Nash") && !b.nameIsFemale("Walter Nash") && !b.nameIsFemale("Rosalind Nash"));
    Balance old;
    CHECK(loadNames(R"({"first": ["Walter"], "last": ["Nash"]})", old, report));
    CHECK(old.firstNames.size() == 1 && old.femaleNames.empty());
    Balance bad;
    CHECK(!loadNames(R"({"last": ["Nash"]})", bad, report));
}

// The Brotherhood sees our attack coming from the air (no spies to hunt).
TEST(brotherhood_vertibirds_see_us_coming) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.aerialReconChance = 1.0;
    LogisticsSim sim(g, b, 9);
    InfluenceZone z = raiderZone();
    z.id = "bos_post";
    z.faction = "brotherhood";
    sim.threat().zones().push_back(z);
    sim.threat().rebuild();
    sim.returnTroops(30.0);
    const auto id = sim.orderAssault(0, 25.0, 0.0, BattlePlan::Frontal);
    CHECK(id.has_value());
    if (id) {
        CHECK(sim.battle(*id) != nullptr);
        if (sim.battle(*id)) CHECK(sim.battle(*id)->note == "Their vertibirds saw us coming.");
    }
}

// Relief we send: it marches, joins a settlement's defense before the attack, goes home
// if the fight is over, and comes from a sector's garrison or the reserve.
TEST(relief_we_send) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.ourReliefSpeed = 20000.0;
    LogisticsSim sim(g, b, 3);
    sim.threat().zones().push_back(gunnerZone("gunners_here", {40000, -20000}));
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary", "depot"});
    sim.returnTroops(20.0);
    CHECK(sim.sendRelief(1, "depot", 5.0, -1) == 0);  // nothing under attack there
    CHECK(sim.attackSettlement("depot"));
    const auto id = sim.sendRelief(1, "depot", 8.0, -1);
    CHECK(id != 0);
    CHECK_NEAR(sim.manpower(), 12.0, 1e-9);
    CHECK(sim.ourReliefs().size() == 1);
    const double hours = sim.ourReliefs()[0].arrive - 0.0;
    CHECK(hours > 0.0);
    // from Sanctuary? no: the settlement of ours nearest the depot is the depot itself
    bool arrived = false;
    for (int h = 0; h < 4 && !arrived; ++h) {
        sim.advance(1.0);
        for (const auto& e : sim.drainEvents()) arrived |= e.type == EventType::OurRelief && e.flag;
    }
    CHECK(arrived);
    CHECK(sim.settlement("depot")->garrison >= 4.0);  // they stay to hold it (some lost on the way at most)

    // Too late for a fight that is over: they go home.
    LogisticsSim late(g, b, 4);
    late.threat().zones().push_back(gunnerZone("gunners_here", {40000, -20000}));
    late.threat().rebuild();
    late.setOwnedSettlements({"sanctuary", "depot"});
    late.returnTroops(20.0);
    CHECK(late.attackSettlement("depot"));
    CHECK(late.sendRelief(1, "depot", 10.0, -1) != 0);
    CHECK(late.withdrawSettlement("depot"));
    for (int h = 0; h < 4; ++h) late.advance(1.0);
    CHECK_NEAR(late.manpower(), 20.0, 1e-9);
}

// The Relief page's advice: where, who, how long they hold, the fewest men that bring the
// chance up to reliefAdviceWin, and whether they come in time.
TEST(relief_advice_says_how_many_and_if_in_time) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.ourReliefSpeed = 20000.0;
    LogisticsSim sim(g, b, 3);
    sim.threat().zones().push_back(gunnerZone("gunners_here", {40000, -20000}));
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary", "depot"});
    sim.returnTroops(30.0);
    CHECK(!sim.reliefAdvice(1, "depot", -1).ok);  // nothing under attack there
    CHECK(sim.attackSettlement("depot"));
    const auto a = sim.reliefAdvice(1, "depot", -1);
    CHECK(a.ok);
    CHECK(a.where == g.node(g.find("depot")).name);
    CHECK(!a.fighting && a.hoursLeft > 0.0);
    CHECK_NEAR(a.available, 30.0, 1e-9);
    CHECK(a.advised >= 0 && a.advised <= 30);
    CHECK(a.winWith >= a.winAlone);
    // the advice is the fewest: one man fewer falls short (unless none were needed)
    if (a.advised > 0 && a.winWith >= b.reliefAdviceWin) {
        Balance strict = b;
        strict.reliefAdviceWin = a.winWith + 1e-9;
        LogisticsSim s2(g, strict, 3);
        s2.threat().zones().push_back(gunnerZone("gunners_here", {40000, -20000}));
        s2.threat().rebuild();
        s2.setOwnedSettlements({"sanctuary", "depot"});
        s2.returnTroops(30.0);
        CHECK(s2.attackSettlement("depot"));
        CHECK(s2.reliefAdvice(1, "depot", -1).advised >= a.advised);
    }
    // nobody in the reserve: nothing to send, all there is (0) advised
    LogisticsSim empty(g, b, 3);
    empty.threat().zones().push_back(gunnerZone("gunners_here", {40000, -20000}));
    empty.threat().rebuild();
    empty.setOwnedSettlements({"sanctuary", "depot"});
    CHECK(empty.attackSettlement("depot"));
    const auto e = empty.reliefAdvice(1, "depot", -1);
    CHECK(e.ok && e.available == 0.0 && e.advised == 0);
    CHECK_NEAR(e.winWith, e.winAlone, 1e-12);
    // slow relief: not in time
    Balance slow = b;
    slow.ourReliefSpeed = 100.0;
    LogisticsSim far(g, slow, 3);
    far.threat().zones().push_back(gunnerZone("gunners_here", {40000, -20000}));
    far.threat().rebuild();
    far.setOwnedSettlements({"sanctuary"});
    far.returnTroops(30.0);
    far.setOwnedSettlements({"sanctuary", "depot"});
    CHECK(far.attackSettlement("depot"));
    const auto f = far.reliefAdvice(1, "depot", -1);
    CHECK(f.ok);
    CHECK(f.hoursThere > 0.0);
    CHECK(f.inTime == (f.hoursThere <= f.hoursLeft));
}

// Outdoor site hazards outside any sector still name their faction on threat samples,
// threat reports, ambushes, and raids; unnamed hazards fall back instead of logging blank.
TEST(hazard_ambush_faction) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.ambushPerHour = {0.0, 10.0, 10.0, 10.0, 10.0, 10.0};
    b.minHoldHours = 0.5;
    b.maxHoldHours = 0.5;
    LogisticsSim sim(g, b, 17);
    const Vec2 mid = lerp(g.node(0).pos, g.node(1).pos, 0.5);
    Site s;
    s.id = "roadside_ghouls";
    s.name = "Roadside Ghouls";
    s.pos = mid;
    s.native = "ghouls";
    s.people = {mid};
    sim.sites() = {s};
    sim.setNativeGone("dummy", true);  // triggers rebuildThreat()

    const EdgeIndex e = 0;  // sanctuary -> a
    CHECK(sim.threat().edgeSample(e).zoneIndex < 0);
    CHECK(sim.threat().edgeSample(e).faction == "ghouls");
    CHECK(threatReport(sim, g).find("Ghouls") != std::string::npos);

    DispatchOrder o = order("sanctuary", "depot", someCargo());
    o.escortPower = 0.0;
    CHECK(sim.dispatch(o));

    std::string ambushFaction;
    std::string raidFaction;
    for (int i = 0; i < 40 && raidFaction.empty(); ++i) {
        sim.advance(0.25);
        for (const auto& ev : sim.drainEvents()) {
            if (ev.type == EventType::AmbushStarted) ambushFaction = ev.faction;
            if (ev.type == EventType::Raided) raidFaction = ev.faction;
        }
    }
    CHECK(ambushFaction == "ghouls");
    CHECK(raidFaction == "ghouls");

    // Fallback when a hazard has no faction label at all: never emit an empty faction.
    LogisticsSim unnamed(g, b, 19);
    unnamed.threat().hazards().push_back({mid, 3.0, 2000.0});
    unnamed.threat().rebuild();
    CHECK(unnamed.dispatch(o));
    std::string fallbackFaction;
    for (int i = 0; i < 40 && fallbackFaction.empty(); ++i) {
        unnamed.advance(0.25);
        for (const auto& ev : unnamed.drainEvents())
            if (ev.type == EventType::AmbushStarted) fallbackFaction = ev.faction;
    }
    CHECK(!fallbackFaction.empty());
}

// Standing-actor spawn check: dry open ground is clear; water and solid obstacles block it,
// while low curbs and high roofs do not.
TEST(world_clear_spot) {
    WorldMap w;
    std::array<float, 33 * 33> heights{};
    heights.fill(100.0f);
    w.addCell(0, 0, 50.0, heights);
    w.addObstacle({{{500.0, 500.0}, 120.0, 120.0, 0.0, 90.0, 300.0}, ObstacleKind::Thing});
    w.addObstacle({{{900.0, 500.0}, 100.0, 100.0, 0.0, 300.0, 500.0}, ObstacleKind::Thing});  // high roof

    const auto open = w.clearSpot({200.0, 200.0}, 100.0);
    CHECK(open.has_value());
    if (open) CHECK_NEAR(*open, 100.0, 1e-3);
    CHECK(!w.clearSpot({500.0, 500.0}, 100.0).has_value());  // inside building
    CHECK(w.clearSpot({900.0, 500.0}, 100.0).has_value());   // under high roof

    std::array<float, 33 * 33> wet{};
    wet.fill(40.0f);
    w.addCell(1, 0, 50.0, wet);
    CHECK(!w.clearSpot({4500.0, 200.0}, 50.0).has_value());  // underwater
}

// A marching Barrage army reserves its covering battery against automatic road-ambush fire,
// so ambushes along the road do not silently downgrade the ordered Barrage to Frontal.
TEST(barrage_march_reserves_battery_against_road_ambushes) {
    RoadGraph g = makeGraph();
    g.addNode({"approach_raider_den", "Raider Den approach", NodeKind::Junction, {40000, 0},
               0.0, "", "", "", "raider_den"});
    g.addEdge("bridge", "approach_raider_den", RoadKind::Dirt);
    Balance b = quietBalance();
    b.artilleryNode = "sanctuary";
    b.artilleryRange = 80000.0;
    b.artilleryMinRange = 1000.0;
    b.artilleryReloadHours = 12.0;
    b.baseHoldHours = 0.5;
    b.maxHoldHours = 1.0;
    b.ambushPerHour = {0.0, 0.8, 0.8, 0.8, 0.8, 0.8};
    LogisticsSim sim(g, b, 17);
    sim.setOwnedSettlements({"sanctuary"});
    sim.threat().zones().push_back({"raider_den", "raiders", {40000, 0}, 8000.0, 3.0});
    sim.threat().rebuild();
    sim.setArtillery(true);
    sim.setArtilleryShells(1);
    sim.returnTroops(40.0);

    std::uint32_t immediate = 0;
    sim.learnSector(sim.findZone("raider_den"), KnowledgeLevel::Found, "Scouted");
    const auto march = sim.startMarch(LogisticsSim::OrderKind::Assault, "raider_den", 30.0, 0.0,
                                      BattlePlan::Barrage, &immediate);
    CHECK(march.has_value() && *march > 0 && immediate == 0);
    CHECK(sim.batteryReservedForBarrage({20000.0, 0.0}));

    // Even a heavily pressured escort convoy ambushed nearby must not steal the battery.
    auto o = order("sanctuary", "depot", someCargo());
    o.escortTroops = 3.0;
    o.escortPower = 18.0;
    CHECK(sim.dispatch(o));

    std::uint32_t battleId = 0;
    bool ambushSeen = false;
    bool artilleryBeforeBattle = false;
    bool barrageFiredForBattle = false;
    for (int i = 0; i < 240 && battleId == 0; ++i) {
        sim.advance(0.25);
        for (const auto& ev : sim.drainEvents()) {
            if (ev.type == EventType::AmbushStarted) ambushSeen = true;
            if (ev.type == EventType::BattleStarted) battleId = ev.battle;
            if (ev.type == EventType::ArtilleryFired) {
                if (battleId == 0 && ev.zone != 0) artilleryBeforeBattle = true;
                if (ev.zone == 0) barrageFiredForBattle = true;
            }
        }
    }
    CHECK(ambushSeen);
    CHECK(!artilleryBeforeBattle);
    CHECK(battleId > 0);
    const Battle* fight = sim.battle(battleId);
    CHECK(fight != nullptr);
    if (fight) {
        CHECK(fight->plan == BattlePlan::Barrage);
        CHECK(fight->artillery > 0.0);
    }
    CHECK(barrageFiredForBattle);
    CHECK(sim.artilleryShells() == 0);
}

// Entering an interior holdout with zero generic game-placed defenders spawns extras up to
// insideExtrasMax and finishes cleanly when those extras are cleared.
TEST(enter_inside_spawns_extras_when_no_game_heads_present) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.insideExtrasMax = 6;
    LogisticsSim sim(g, b, 23);
    sim.setOwnedSettlements({"sanctuary"});
    sim.threat().zones().push_back({"bos_station", "brotherhood", {40000, 0}, 8000.0, 4.0});
    sim.threat().rebuild();
    Site st;
    st.id = "bos_station_site";
    st.name = "Station";
    st.pos = {40000, 0};
    st.native = "brotherhood";
    st.folkOut = 3;
    st.folkIn = 6;
    sim.sites() = {st};
    sim.markProvincesStale();
    sim.ensureProvinces();
    sim.returnTroops(40.0);

    const auto id = sim.sendOrder(LogisticsSim::OrderKind::Assault, "bos_station", 40.0, 0.0, BattlePlan::Frontal,
                                  LogisticsSim::OrderIssuer::Simulation);
    CHECK(id.has_value());
    if (!id) return;
    CHECK(sim.takeBattle3D(*id));
    CHECK(sim.resolveBattle3D(*id, 0.0, 1000.0, 1));
    const Battle* fight = sim.battle(*id);
    CHECK(fight && fight->outcome == BattleOutcome::Ongoing && fight->fightingInside());

    const auto entry = sim.enterInside(*id, 0, 0);
    CHECK(entry.ok);
    CHECK(entry.extras >= 1 && entry.extras <= b.insideExtrasMax);
    CHECK(entry.heads == entry.extras);
    CHECK(sim.insideReport(*id, entry.extras, 0.0, true) == 2);
    CHECK(sim.threat().zones()[0].playerHeld);
}

// Wall-snapped tent/table align parallel against a nearby tall wall, tabletop light/dressing
// sit flush at parent.z + parent.maxZ - child.minZ, and urban camp walls take wall flags.
TEST(camp_wall_snap_and_surface_dressing) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> flat{};
    flat.fill(1000.0f);
    for (int cx = 0; cx < 3; ++cx)
        for (int cy = 0; cy < 3; ++cy) world->addCell(cx, cy, 0.0, flat);
    GroundMap g;
    g.world = world;
    const Vec2 center{6144, 6144};
    // Tall wall just south of camp core; its north face runs east-west facing north (0 deg).
    Footprint wall;
    wall.center = {6144, 6144 - 500};
    wall.halfX = 450;
    wall.halfY = 120;
    wall.zMin = 990;
    wall.zMax = 1400;
    const PieceShape tableShape{48, 28, 0, 0, 44, 0, 44};
    const PieceShape lightShape{10, 10, 0, 0, 32, -2, 30};
    const PieceShape dressShape{14, 12, 0, 0, 20, -1, 19};
    const PieceShape crateShape{25, 28, 0, 0, 51, 0, 51};
    const PieceShape tentShape{160, 110, 0, 0, 240, 0, 240};
    const PieceShape wallFlagShape{95, 7, 0, 0, 104, 0, 104};
    std::vector<CampItem> kit{
        {CampRole::Flag, 1, 0.0, {24, 22, 0, 0, 217, 0, 217}},
        {CampRole::WallFlag, 9, 0.0, wallFlagShape},
        {CampRole::Fire, 2, 0.0, {50, 50, 0, 0, 40, 0, 40}},
        {CampRole::Tent, 3, 0.0, tentShape},
        {CampRole::Bed, 4, 8.0, {35, 70, 0, 0, 14, 0, 14}},
        {CampRole::Crate, 5, 5.0, crateShape},
        {CampRole::Table, 10, 3.0, tableShape},
        {CampRole::Seat, 11, 5.0, {22, 22, 0, 0, 36, 0, 36}},
        {CampRole::Light, 12, 3.0, lightShape},
        {CampRole::Dressing, 13, 3.0, dressShape},
    };
    CampOrder order;
    order.center = center;
    order.z = 1000;
    order.reach = 900;
    order.enemyHeading = 0.0;
    order.tents = 1;
    order.beds = 2;
    order.tables = 1;
    order.crates = 2;
    order.seats = 2;
    order.lights = 2;
    order.dressing = 2;
    order.seed = 99;
    const CampPlan plan = planCamp(g, {wall}, {}, kit, order);
    CHECK(plan.ok);

    const CampPiece* table = nullptr;
    const CampPiece* tent = nullptr;
    const CampPiece* pole = nullptr;
    const CampPiece* banner = nullptr;
    int onTable = 0;
    for (const auto& p : plan.pieces) {
        if (p.role == CampRole::Table) table = &p;
        if (p.role == CampRole::Tent) tent = &p;
        if (p.role == CampRole::Flag) pole = &p;
        if (p.role == CampRole::WallFlag) banner = &p;
    }
    CHECK(table != nullptr && tent != nullptr && pole != nullptr);
    CHECK(banner == nullptr);  // every side of the only wall is too near the pole (kFlagSpacing)
    auto snappedToNorthFace = [&](const CampPiece* p, const PieceShape& s) {
        if (!p) return false;
        const double expectedY = wall.center.y + wall.halfY + s.halfY + 18.0;
        const bool facingOut = p->at.heading <= 1.0 || p->at.heading >= 359.0;
        return facingOut && std::abs(p->at.pos.y - expectedY) < 1.5 &&
               std::abs(p->at.pos.x - wall.center.x) <= wall.halfX;
    };
    // since the camp's brief: beds lie in a row against the wall too (head to it or along it)
    const PieceShape bedShape{35, 70, 0, 0, 14, 0, 14};
    bool bedOnWall = false;
    for (const auto& p : plan.pieces) {
        if (p.role != CampRole::Bed) continue;
        const bool head = p.at.heading <= 1.0 || p.at.heading >= 359.0;
        const double across = head ? bedShape.halfY : bedShape.halfX;
        bedOnWall |= std::abs(p.at.pos.y - (wall.center.y + wall.halfY + across + 18.0)) < 1.5 &&
                     std::abs(p.at.pos.x - wall.center.x) <= wall.halfX;
    }
    // ... and the fire against the wall (Bethesda's fires mostly stand against something solid)
    const CampPiece* fire = nullptr;
    for (const auto& p : plan.pieces)
        if (p.role == CampRole::Fire) fire = &p;
    CHECK(snappedToNorthFace(tent, tentShape) || snappedToNorthFace(table, tableShape) || bedOnWall ||
          snappedToNorthFace(fire, PieceShape{50, 50, 0, 0, 40, 0, 40}));
    if (table) {
        for (const auto& p : plan.pieces) {
            if (p.role != CampRole::Light && p.role != CampRole::Dressing) continue;
            if (distance(p.at.pos, table->at.pos) > tableShape.halfX + 4.0) continue;
            const PieceShape& cs = p.role == CampRole::Light ? lightShape : dressShape;
            const double expectedZ = table->at.z + tableShape.maxZ - 2.0 - std::max(0.0, cs.minZ);
            CHECK_NEAR(p.at.z, expectedZ, 1e-3);
            ++onTable;
        }
    }
    CHECK(onTable >= 2);
}

// Watch post horseshoe bunker places curved angled barriers around the watch post, and higher
// Site::stage enriches campOrderFor with tables, lights, dressing, crates, and barriers.
TEST(camp_sandbag_bunker_and_stage_growth) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> flat{};
    flat.fill(1000.0f);
    for (int cx = 0; cx < 3; ++cx)
        for (int cy = 0; cy < 3; ++cy) world->addCell(cx, cy, 0.0, flat);
    GroundMap g;
    g.world = world;
    std::vector<CampItem> kit{
        {CampRole::Flag, 1, 0.0, {24, 22, 0, 0, 217, 0, 217}},
        {CampRole::Fire, 2, 0.0, {50, 50, 0, 0, 40, 0, 40}},
        {CampRole::Watch, 6, 5.0, {150, 75, 0, 0, 115, 0, 115}},
        {CampRole::Barrier, 7, 12.0, {72, 27, 0, 0, 67, -2, 65}},
        {CampRole::Dressing, 13, 3.0, {14, 12, 0, 0, 20, -1, 19}},
    };
    CampOrder order;
    order.center = {6144, 6144};
    order.z = 1000;
    order.reach = 1000;
    order.enemyHeading = 0.0;
    order.watches = 1;
    order.barriers = 3;
    order.dressing = 2;
    order.seed = 77;
    const CampPlan plan = planCamp(g, {}, {}, kit, order);
    CHECK(plan.ok && plan.watches.size() == 1);
    const auto& w = plan.watches[0];
    int centerB = 0, leftB = 0, rightB = 0;
    auto deltaDeg = [](double a, double b) {
        double d = std::fmod(a - b + 540.0, 360.0) - 180.0;
        return d;
    };
    for (const auto& p : plan.pieces) {
        if (p.role != CampRole::Barrier) continue;
        if (distance(p.at.pos, w.pos) > 350.0) continue;
        const double d = deltaDeg(p.at.heading, w.heading);
        if (std::abs(d) < 2.0) ++centerB;
        else if (std::abs(d + 22.0) < 2.0) ++leftB;
        else if (std::abs(d - 22.0) < 2.0) ++rightB;
    }
    CHECK(centerB == 1 && leftB == 1 && rightB == 1);

    RoadGraph rg = makeGraph();
    Balance b;
    LogisticsSim sim(rg, b, 5);
    InfluenceZone ours = raiderZone();
    ours.id = "held_sector";
    ours.center = {40000, 0};
    ours.radius = 12000;
    ours.playerHeld = true;
    ours.garrison = 6.0;
    InfluenceZone enemy = raiderZone();
    enemy.id = "enemy_sector";
    enemy.center = {60000, 0};
    sim.threat().zones() = {ours, enemy};
    sim.threat().rebuild();
    sim.updateZoneActivity();
    Site site;
    site.id = "held_site";
    site.name = "Held Site";
    site.pos = {40000, 0};
    site.stage = 0.0;
    sim.sites() = {site};
    sim.markProvincesStale();
    sim.ensureProvinces();

    const CampOrder s0 = sim.campOrderFor(0, 12);
    CHECK_NEAR(s0.stage, 0.0, 1e-9);
    CHECK(s0.tables == 0 && s0.seats >= 2 && s0.lights == 1 && s0.dressing == 1);

    sim.sites()[0].stage = 0.8;
    const CampOrder s1 = sim.campOrderFor(0, 12);
    CHECK_NEAR(s1.stage, 0.8, 1e-9);
    CHECK(s1.tables == 1 && s1.dressing == 1);

    sim.sites()[0].stage = 2.0;
    const CampOrder s2 = sim.campOrderFor(0, 12);
    CHECK_NEAR(s2.stage, 2.0, 1e-9);
    CHECK(s2.tables == 1 && s2.lights == 2 && s2.dressing == 3);
    CHECK(s2.crates > s0.crates && s2.barriers > s0.barriers);
}

TEST(remnant_and_rabble_have_no_relief) {
    // Rabble factions have zero relief in both built-in defaults and data/DPLC/balance.json.
    Balance def;
    CHECK_NEAR(def.doctrine("raiders").relief, 0.0, 1e-9);
    CHECK_NEAR(def.doctrine("supermutants").relief, 0.0, 1e-9);
    CHECK_NEAR(def.doctrine("forged").relief, 0.0, 1e-9);
    CHECK_NEAR(def.doctrine("triggermen").relief, 0.0, 1e-9);

    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.reliefAfterRounds = 1;
    b.reliefSpeed = 12000.0;

    // Two adjacent supermutant zones: assault never triggers EnemyRelief.
    {
        LogisticsSim sm(g, b, 201);
        InfluenceZone m1;
        m1.id = "sm1";
        m1.faction = "supermutants";
        m1.center = {40000, 0};
        m1.radius = 8000;
        m1.strength = 3.0;
        InfluenceZone m2 = m1;
        m2.id = "sm2";
        m2.center = {55000, 0};
        sm.threat().zones() = {m1, m2};
        sm.threat().rebuild();
        sm.returnTroops(60.0);
        const auto id = sm.orderAssault(0, 40.0, 0.0, BattlePlan::Siege);
        CHECK(id.has_value());
        sm.advance(4.0);
        CHECK(sm.activeEnemyReliefs().empty());
        CHECK(sm.reliefOnWay(*id) == 0.0);
        for (const auto& e : sm.drainEvents()) CHECK(e.type != EventType::EnemyRelief);
    }

    // Destroyed Brotherhood: no relief, no feints, no aerial recon.
    {
        Balance bb = quietBalance();
        bb.reliefAfterRounds = 1;
        bb.aerialReconChance = 1.0;
        for (auto& d : bb.doctrines) {
            if (d.faction == "brotherhood") {
                d.relief = 100.0;
                d.feint = 1.0;
                d.attackPerDay = 0.0;
            }
        }
        LogisticsSim bos(g, bb, 202);
        InfluenceZone z1;
        z1.id = "bos1";
        z1.faction = "brotherhood";
        z1.center = {40000, 0};
        z1.radius = 8000;
        z1.strength = 3.0;
        InfluenceZone z2 = z1;
        z2.id = "bos2";
        z2.center = {55000, 0};
        bos.threat().zones() = {z1, z2};
        bos.setFactionStanding("brotherhood", FactionStanding::Destroyed);
        CHECK(bos.factionDestroyed("brotherhood"));
        bos.returnTroops(80.0);
        const auto id = bos.orderAssault(0, 50.0, 0.0, BattlePlan::Siege);
        CHECK(id.has_value());
        if (id && bos.battle(*id)) {
            CHECK(bos.battle(*id)->note.find("vertibirds") == std::string::npos);
        }
        bos.advance(3.0);
        CHECK(bos.activeEnemyReliefs().empty());
        CHECK(bos.reliefOnWay(*id) == 0.0);

        // No feints from destroyed Brotherhood.
        bos.threat().zones()[0].playerHeld = true;
        bos.threat().zones()[0].garrison = 10.0;
        bos.setOwnedSettlements({"sanctuary", "depot"});
        bos.threat().zones()[1].center = {75000, 0};
        bos.threat().rebuild();
        if (bos.attackSettlement("depot")) {
            const int depotKey = 100000 + static_cast<int>(g.find("depot"));
            CHECK(bos.feintAt(depotKey) == 0);
        }
    }

    // Destroyed Institute: no relief, no feints, no offensive counterattacks, settlement attacks, or enemy posts.
    {
        Balance bi = quietBalance();
        bi.enemyPostPerDay = 50.0;
        for (auto& d : bi.doctrines) {
            if (d.faction == "institute") {
                d.relief = 100.0;
                d.feint = 1.0;
                d.attackPerDay = 50.0;
                d.postsCalm = 2.0;
                d.postsTight = 4.0;
            }
        }
        LogisticsSim inst(g, bi, 203);
        InfluenceZone held;
        held.id = "held_inst";
        held.faction = "institute";
        held.center = {40000, 0};
        held.radius = 8000;
        held.strength = 3.0;
        held.playerHeld = true;
        held.garrison = 10.0;
        InfluenceZone guard;
        guard.id = "fort_hagen";
        guard.faction = "institute";
        guard.center = {75000, 0};
        guard.radius = 8000;
        guard.strength = 3.0;
        inst.threat().zones() = {held, guard};
        inst.setOwnedSettlements({"sanctuary", "depot"});
        inst.setFactionStanding("institute", FactionStanding::Destroyed);
        CHECK(inst.factionDestroyed("institute"));
        CHECK(inst.factionDestroyed("synths"));
        CHECK(inst.threat().zones()[1].activity > 0.0);  // surviving synths still guard their site
        CHECK(!inst.attackSettlement("depot"));           // destroyed Institute never attacks settlements
        inst.advance(48.0);
        CHECK(!inst.threat().zones()[0].underAttack);
        CHECK(!inst.settlement("depot")->underAttack);
        CHECK(inst.threat().enemyPosts().empty());
        CHECK(inst.activeEnemyReliefs().empty());
    }
}

TEST(dynamic_relief_triggers_early_and_hits_checkpoints) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.reliefAfterRounds = 5;  // high default threshold: pressured battle must trigger early (round 0)
    b.reliefSpeed = 10000.0;
    for (auto& d : b.doctrines) {
        if (d.faction == "gunners") {
            d.relief = 100.0;
            d.defense = {1.0, 0.0, 0.0, 0.0, 0.0, 0.0};
        }
        if (d.faction == "brotherhood") {
            d.relief = 100.0;
            d.defense = {1.0, 0.0, 0.0, 0.0, 0.0, 0.0};
        }
    }

    // 1. Baseline without checkpoint: pressured assault triggers relief at round 0 before reliefAfterRounds.
    double baseTroops = 0.0;
    double baseHours = 0.0;
    {
        LogisticsSim sim(g, b, 211);
        sim.threat().zones().push_back(gunnerZone("g1", {20000, 0}));
        sim.threat().zones().push_back(gunnerZone("g2", {60000, 0}));
        sim.threat().rebuild();
        sim.returnTroops(80.0);
        const auto id = sim.orderAssault(0, 40.0, 0.0, BattlePlan::Siege);
        CHECK(id.has_value());
        sim.advance(0.25);  // round is still 0, but ours >= enemy * 1.4 triggers immediate relief
        CHECK(sim.battle(*id) && sim.battle(*id)->round == 0);
        const auto rels = sim.activeEnemyReliefs();
        CHECK(rels.size() == 1);
        if (!rels.empty()) {
            baseTroops = rels[0].troops;
            baseHours = rels[0].hoursLeft;
            CHECK(rels[0].fromZone == 1);
            CHECK(rels[0].targetZone == 0);
            CHECK(!rels[0].airOrRelay);
            CHECK(baseTroops >= 1.0 && baseHours > 0.5);
        }
    }

    // 2. Manned checkpoint at Old Bridge (40000, 0) lies directly on segment (60000,0) -> (20000,0).
    {
        LogisticsSim sim(g, b, 211);
        sim.threat().zones().push_back(gunnerZone("g1", {20000, 0}));
        sim.threat().zones().push_back(gunnerZone("g2", {60000, 0}));
        sim.threat().rebuild();
        sim.returnTroops(80.0);
        CHECK(sim.addCheckpoint("bridge", 1.0, 2.0).has_value());
        const auto id = sim.orderAssault(0, 40.0, 0.0, BattlePlan::Siege);
        CHECK(id.has_value());
        sim.advance(0.25);
        const auto rels = sim.activeEnemyReliefs();
        CHECK(rels.size() == 1);
        if (!rels.empty()) {
            CHECK(rels[0].seen);
            CHECK(rels[0].troops < baseTroops);
            CHECK(rels[0].hoursLeft > baseHours + 0.4);
        }
        bool sawIntercept = false;
        for (const auto& e : sim.drainEvents())
            sawIntercept |= e.type == EventType::EnemyRelief && e.note.find("intercepted") != std::string::npos;
        CHECK(sawIntercept);
    }

    // 3. Small relief turned back completely by our checkpoint (troops < 1.0).
    {
        Balance smallB = b;
        smallB.reliefShare = 0.1;  // ~1 troop relief from g2
        LogisticsSim sim(g, smallB, 212);
        sim.threat().zones().push_back(gunnerZone("g1", {20000, 0}));
        sim.threat().zones().push_back(gunnerZone("g2", {60000, 0}));
        sim.threat().rebuild();
        sim.returnTroops(80.0);
        CHECK(sim.addCheckpoint("bridge", 2.0, 4.0).has_value());
        const auto id = sim.orderAssault(0, 40.0, 0.0, BattlePlan::Siege);
        CHECK(id.has_value());
        sim.advance(0.25);
        CHECK(sim.activeEnemyReliefs().empty());
        bool turnedBack = false;
        for (const auto& e : sim.drainEvents())
            turnedBack |= e.type == EventType::EnemyRelief && !e.flag && e.note.find("turned back") != std::string::npos;
        CHECK(turnedBack);
    }

    // 4. Intact hostile Brotherhood with no second sector sends Vertibirds from The Prydwen (fromZone == -2).
    {
        LogisticsSim bos(g, b, 213);
        InfluenceZone cpd;
        cpd.id = "cambridge_pd";
        cpd.faction = "brotherhood";
        cpd.center = {20000, 0};
        cpd.radius = 6000;
        cpd.strength = 4.0;
        bos.threat().zones().push_back(cpd);
        bos.setFactionStanding("brotherhood", FactionStanding::Hostile);
        bos.returnTroops(100.0);
        const auto id = bos.orderAssault(0, 60.0, 0.0, BattlePlan::Siege);
        CHECK(id.has_value());
        bos.advance(0.25);
        const auto rels = bos.activeEnemyReliefs();
        CHECK(rels.size() == 1);
        if (!rels.empty()) {
            CHECK(rels[0].fromZone == -2);
            CHECK(rels[0].fromName == "The Prydwen");
            CHECK(rels[0].airOrRelay);
            CHECK(rels[0].troops >= 3.0 && rels[0].troops <= 8.0);
        }
    }
}

TEST(relief_after_sector_falls_counterattacks_or_pulls_back) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.reliefAfterRounds = 1;
    b.reliefSpeed = 5000.0;  // slow relief (~8 hours across 40000 units)
    b.reliefMax = 1;
    for (auto& d : b.doctrines) {
        if (d.faction == "gunners") {
            d.relief = 100.0;
            d.defense = {1.0, 0.0, 0.0, 0.0, 0.0, 0.0};
        }
    }

    // Case 1: relief arrives after sector fell and outnumbers/matches small garrison -> launches immediate counterattack.
    {
        LogisticsSim sim(g, b, 221);
        sim.threat().zones().push_back(gunnerZone("g1", {20000, 0}));
        InfluenceZone g2 = gunnerZone("g2", {60000, 0});
        g2.strength = 6.0;  // large relief (~7 troops)
        sim.threat().zones().push_back(g2);
        sim.threat().rebuild();
        sim.returnTroops(100.0);
        const auto id = sim.orderAssault(0, 40.0, 0.0, BattlePlan::Siege);
        CHECK(id.has_value());
        sim.advance(0.25);  // relief dispatched
        CHECK(sim.activeEnemyReliefs().size() == 1);

        // Player wins the battle in 3D quickly while relief is still hours away.
        CHECK(sim.takeBattle3D(*id));
        CHECK(sim.resolveBattle3D(*id, 0.0, 100.0, 1));
        CHECK(sim.threat().zones()[0].playerHeld);
        // Leave a tiny garrison so incoming relief chooses to counterattack.
        sim.assignGarrison(0, -(sim.threat().zones()[0].garrison - 3.0));
        CHECK_NEAR(sim.threat().zones()[0].garrison, 3.0, 1e-6);
        sim.drainEvents();

        // Advance until relief arrives (~8 hours).
        bool counterAttackEvent = false;
        bool defenseBattleStarted = false;
        for (int i = 0; i < 40; ++i) {
            sim.advance(0.25);
            for (const auto& e : sim.drainEvents()) {
                if (e.type == EventType::EnemyRelief && e.note.find("counterattacked") != std::string::npos)
                    counterAttackEvent = true;
                if (e.type == EventType::BattleStarted && e.battleKind == BattleKind::ZoneDefense && e.zone == 0)
                    defenseBattleStarted = true;
            }
            if (counterAttackEvent && defenseBattleStarted) break;
        }
        CHECK(counterAttackEvent && defenseBattleStarted);
    }

    // Case 2: relief arrives after sector fell, sees strong garrison -> pulls back without fighting.
    {
        LogisticsSim sim(g, b, 222);
        sim.threat().zones().push_back(gunnerZone("g1", {20000, 0}));
        sim.threat().zones().push_back(gunnerZone("g2", {60000, 0}));
        sim.threat().rebuild();
        sim.returnTroops(100.0);
        const auto id = sim.orderAssault(0, 40.0, 0.0, BattlePlan::Siege);
        CHECK(id.has_value());
        sim.advance(0.25);
        CHECK(sim.activeEnemyReliefs().size() == 1);

        CHECK(sim.takeBattle3D(*id));
        CHECK(sim.resolveBattle3D(*id, 0.0, 100.0, 1));
        CHECK(sim.threat().zones()[0].playerHeld);
        CHECK(sim.threat().zones()[0].garrison >= 30.0);
        sim.drainEvents();

        bool pulledBack = false;
        bool anyDefense = false;
        for (int i = 0; i < 40; ++i) {
            sim.advance(0.25);
            for (const auto& e : sim.drainEvents()) {
                if (e.type == EventType::EnemyRelief && !e.flag && e.note.find("pulled back") != std::string::npos)
                    pulledBack = true;
                if (e.type == EventType::BattleStarted && e.battleKind == BattleKind::ZoneDefense)
                    anyDefense = true;
            }
        }
        CHECK(pulledBack && !anyDefense);
        CHECK(sim.activeEnemyReliefs().empty());
    }
}

TEST(spy_jams_enemy_relief) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.spyHome = "sanctuary";
    b.agentSpeed = 1e6;  // instant agent arrival
    b.spyHours = 48.0;   // stays inside sector while battle runs
    b.reliefAfterRounds = 1;
    b.reliefSpeed = 10000.0;
    b.reliefMax = 1;
    for (auto& d : b.doctrines) {
        if (d.faction == "gunners") {
            d.relief = 100.0;
            d.defense = {1.0, 0.0, 0.0, 0.0, 0.0, 0.0};
        }
    }

    // Baseline without spy.
    double baseTroops = 0.0;
    double baseHours = 0.0;
    {
        LogisticsSim plain(g, b, 231);
        plain.threat().zones().push_back(gunnerZone("g1", {20000, 0}));
        InfluenceZone g2 = gunnerZone("g2", {60000, 0});
        g2.strength = 6.0;
        plain.threat().zones().push_back(g2);
        plain.threat().rebuild();
        plain.returnTroops(80.0);
        const auto id = plain.orderAssault(0, 40.0, 0.0, BattlePlan::Siege);
        CHECK(id.has_value());
        plain.advance(0.25);
        const auto rels = plain.activeEnemyReliefs();
        CHECK(rels.size() == 1);
        if (!rels.empty()) {
            baseTroops = rels[0].troops;
            baseHours = rels[0].hoursLeft;
        }
    }

    // With arrived spy inside sending sector g2: relief is seen, delayed by 50%, weakened by 20%.
    {
        LogisticsSim spied(g, b, 231);
        spied.threat().zones().push_back(gunnerZone("g1", {20000, 0}));
        InfluenceZone g2 = gunnerZone("g2", {60000, 0});
        g2.strength = 6.0;
        spied.threat().zones().push_back(g2);
        spied.threat().rebuild();
        spied.setOwnedSettlements({"sanctuary"});
        spied.returnTroops(80.0);
        const auto agent = spied.enlist(Rank::Sergeant);
        CHECK(spied.sendSpy(SpyMission::Recon, 1, "", agent) != 0);
        spied.advance(0.25);  // agent arrives at g2
        CHECK(spied.agentIn(1) != nullptr);
        spied.drainEvents();

        const auto id = spied.orderAssault(0, 40.0, 0.0, BattlePlan::Siege);
        CHECK(id.has_value());
        spied.advance(0.25);
        const auto rels = spied.activeEnemyReliefs();
        CHECK(rels.size() == 1);
        if (!rels.empty()) {
            CHECK(rels[0].seen);
            CHECK_NEAR(rels[0].troops, std::max(1.0, std::floor(baseTroops * 0.8)), 1e-6);
            CHECK_NEAR(rels[0].hoursLeft, baseHours * 1.5, 1e-3);
        }
        bool jammedNote = false;
        for (const auto& e : spied.drainEvents())
            jammedNote |= e.type == EventType::EnemyRelief && e.note.find("jammed their radio") != std::string::npos;
        CHECK(jammedNote);
    }
}

TEST(camp_oillamp_no_float_and_wall_banner_facing) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> flat{};
    flat.fill(1000.0f);
    for (int cx = 0; cx < 3; ++cx)
        for (int cy = 0; cy < 3; ++cy) world->addCell(cx, cy, 0.0, flat);
    GroundMap g;
    g.world = world;
    // Tall wall south of camp core; its north face normal points north (bearing 0 deg).
    Footprint wall;
    wall.center = {6144, 6144 - 500};
    wall.halfX = 450;
    wall.halfY = 120;
    wall.zMin = 990;
    wall.zMax = 1400;
    const PieceShape tableShape{52, 24, 0, 0, 56, 0, 56};
    // OilLampOn OBND: [-14, -8, -13] to [14, 10, 37] (negative minZ is light glow below base).
    const PieceShape oilLampShape{14, 9, 0, 1, 50, -13, 37};
    const PieceShape wallFlagShape{95, 7.5, 0, -7.5, 104, -54, 50};
    std::vector<CampItem> kit{
        {CampRole::Flag, 0x16BD74, 0.0, {24, 22, 0, 0, 217, 0, 217}},
        {CampRole::WallFlag, 0x16BD71, 0.0, wallFlagShape},
        {CampRole::Fire, 0x10C3B6, 0.0, {50, 50, 0, 0, 40, 0, 40}},
        {CampRole::Table, 0x1820C, 3.0, tableShape},
        {CampRole::Light, 0x8E7C5, 3.0, oilLampShape},
    };
    CampOrder order;
    order.center = {6144, 6144};
    order.z = 1000;
    order.reach = 900;
    order.enemyHeading = 0.0;
    order.flag = false;  // no pole: the only wall here is too near one for a banner (kFlagSpacing)
    order.tables = 1;
    order.lights = 1;
    order.seed = 42;
    const CampPlan plan = planCamp(g, {wall}, {}, kit, order);
    CHECK(plan.ok);

    const CampPiece* table = nullptr;
    const CampPiece* lamp = nullptr;
    const CampPiece* wallFlag = nullptr;
    for (const auto& p : plan.pieces) {
        if (p.role == CampRole::Table) table = &p;
        if (p.role == CampRole::Light) lamp = &p;
        if (p.role == CampRole::WallFlag) wallFlag = &p;
    }
    CHECK(table != nullptr && lamp != nullptr && wallFlag != nullptr);
    if (table && lamp) {
        // Lamp sits flush on the recessed tabletop (table.z + table.maxZ - 2.0), NOT lifted by -(-13).
        CHECK_NEAR(lamp->at.z, table->at.z + tableShape.maxZ - 2.0, 1e-3);
    }
    if (wallFlag) {
        // North face normal has bearing 0 deg; -Y banner faces outward when heading == 180 deg,
        // and its back (local Y == 0) sits flush at wall face + 1.5 units (not wall face + halfY + 3.0).
        const bool onNorthFace = wallFlag->at.pos.y > wall.center.y + wall.halfY;
        if (onNorthFace) {
            CHECK_NEAR(wallFlag->at.heading, 180.0, 1e-3);
            CHECK_NEAR(wallFlag->at.pos.y, wall.center.y + wall.halfY + 1.5, 1e-3);
        }
    }
}

TEST(camp_urban_stays_near_landmark_and_places_compact_watch) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> flat{};
    flat.fill(1000.0f);
    for (int cx = 0; cx < 4; ++cx)
        for (int cy = 0; cy < 4; ++cy) world->addCell(cx, cy, 0.0, flat);
    GroundMap g;
    g.world = world;
    const Vec2 landmark{8192, 8192};

    // Dense city streets covering the landmark area (no off-road clearing within reach = 1500),
    // plus narrow buildings flanking the avenue so full 306x147 guard post cannot fit.
    std::vector<RoadSegment> roads;
    for (double off : {-900.0, 0.0, 900.0}) {
        roads.push_back({{landmark.x - 1600.0, landmark.y + off}, {landmark.x + 1600.0, landmark.y + off}, 360.0, 990.0, 1010.0});
        roads.push_back({{landmark.x + off, landmark.y - 1600.0}, {landmark.x + off, landmark.y + 1600.0}, 360.0, 990.0, 1010.0});
    }
    std::vector<Footprint> obstacles;
    // Place buildings in the 4 quadrants between streets leaving tight 240-unit corridors.
    for (double bx : {-450.0, 450.0}) {
        for (double by : {-450.0, 450.0}) {
            Footprint bldg;
            bldg.center = {landmark.x + bx, landmark.y + by};
            bldg.halfX = 330.0;
            bldg.halfY = 330.0;
            bldg.zMin = 990.0;
            bldg.zMax = 1500.0;
            obstacles.push_back(bldg);
        }
    }
    // Wide WorkshopGuardPostFurniture (306x147) that does not fit the narrow corridors.
    std::vector<CampItem> kit{
        {CampRole::Flag, 0x16BD74, 0.0, {24, 22, 0, 0, 217, 0, 217}},
        {CampRole::Fire, 0x10C3B6, 0.0, {40, 40, 0, 0, 40, 0, 40}},
        {CampRole::Watch, 0x1A90C4, 5.0, {153, 74, 0, 0, 115, -27, 88}},
        {CampRole::Barrier, 0x72A0C, 12.0, {72, 27, 0, 0, 67, -2, 65}},
    };
    CampOrder order;
    order.center = landmark;
    order.z = 1000;
    order.reach = 1500;
    order.enemyHeading = 0.0;
    order.watches = 1;
    order.barriers = 3;
    order.seed = 108;
    const CampPlan plan = planCamp(g, obstacles, roads, kit, order);
    CHECK(plan.ok);
    // Must stay near the landmark (using nearby street/plaza) instead of drifting ~2500 units away.
    CHECK(distance(plan.core, landmark) <= order.reach * 0.9);
    // Must place a watch post (falling back to compact NPCStandingInvGuardPost 0x0005DD9B when needed).
    CHECK(!plan.watches.empty());
    bool hasWatchPiece = false;
    for (const auto& p : plan.pieces) {
        if (p.role == CampRole::Watch) hasWatchPiece = true;
    }
    CHECK(hasWatchPiece);
}

TEST(set_settlement_artillery_incremental_update) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.artilleryNode = "sanctuary";
    b.artilleryMinRange = 2000.0;
    b.artilleryRange = 50000.0;
    b.batterySelfHoursPerShell = 12.0;
    LogisticsSim sim(g, b, 305);
    sim.setArtillery(true);
    sim.setOwnedSettlements({"sanctuary", "depot"});
    sim.setSettlementArtillery("sanctuary", true);  // arsenal node excluded from auxiliary batteries
    CHECK(sim.artilleryBatteries().empty());
    sim.setSettlementArtillery("depot", true);
    CHECK(sim.artilleryBatteries().size() == 1 && sim.artilleryBatteries()[0].node == "depot");
    CHECK(sim.artilleryCovers({70000, 0}));  // 10000 units from depot (80000, 0)
    sim.advance(24.0);
    const double depotShells = sim.artilleryBatteries()[0].shells;
    CHECK(depotShells >= 1.0);
    // Re-confirming an existing battery preserves its accumulated shells.
    sim.setSettlementArtillery("depot", true);
    CHECK_NEAR(sim.artilleryBatteries()[0].shells, depotShells, 1e-9);
    // Removing guns removes the battery; losing ownership also prunes it.
    sim.setSettlementArtillery("depot", false);
    CHECK(sim.artilleryBatteries().empty());
    sim.setSettlementArtillery("depot", true);
    CHECK(sim.artilleryBatteries().size() == 1);
    sim.setOwnedSettlements({"sanctuary"});
    CHECK(sim.artilleryBatteries().empty());
}

TEST(camp_vignette_pallet_stacking_and_safe_rear) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> flat{};
    flat.fill(1000.0f);
    for (int cx = 0; cx < 3; ++cx)
        for (int cy = 0; cy < 3; ++cy) world->addCell(cx, cy, 0.0, flat);
    GroundMap g;
    g.world = world;

    const std::string vJson = R"({
      "vignettes": [
        {
          "id": "supply_pallet_test",
          "slot": "supply",
          "biomes": ["any"],
          "factions": ["minutemen"],
          "halfX": 90,
          "halfY": 80,
          "pieces": [
            {"role": "crate", "form": "0x000C3885", "dx": 0, "dy": 0, "dz": 0, "yaw": 0, "onParent": -1},
            {"role": "crate", "form": "0x000211F5", "dx": -20, "dy": 0, "dz": 0, "yaw": 6, "onParent": 0},
            {"role": "light", "form": "0x0008E7C5", "dx": 0, "dy": 0, "dz": 0, "yaw": 0, "onParent": 1}
          ]
        },
        {
          "id": "civilian_clinic_test",
          "slot": "civilian",
          "biomes": ["any"],
          "factions": ["minutemen"],
          "siteRoles": ["hospital"],
          "safeRearOnly": true,
          "halfX": 90,
          "halfY": 70,
          "pieces": [
            {"role": "decor", "form": "0x0018AF95", "dx": 0, "dy": 0, "dz": 0, "yaw": 0, "onParent": -1}
          ]
        }
      ]
    })";
    VignetteLibrary lib;
    ConfigReport rep;
    CHECK(loadVignettes(vJson, lib, rep));
    CHECK(rep.ok());
    CHECK(lib.vignettes.size() == 2);
    auto shapeOf = [](std::uint32_t f) -> PieceShape {
        if (f == 0xC3885) return {64, 64, 2, 0, 18, 0, 18};
        if (f == 0x211F5) return {25, 27.5, 0, -0.5, 51, 0, 51};
        if (f == 0x8E7C5) return {14, 9, 0, 1, 50, -13, 37};
        if (f == 0x18AF95) return {65, 46, 0, 1, 200, 0, 200};
        return {32, 32, 0, 0, 64, 0, 64};
    };
    populateVignetteShapes(lib, shapeOf);

    std::vector<CampItem> kit{
        {CampRole::Flag, 0x16BD74, 0.0, {24, 22, 0, 0, 217, 0, 217}},
        {CampRole::Fire, 0x10C3B6, 0.0, {23, 91, -23, 45, 157, -4, 153}},
        {CampRole::Crate, 0x211F5, 5.0, shapeOf(0x211F5)},
        {CampRole::Light, 0x8E7C5, 3.0, shapeOf(0x8E7C5)},
        {CampRole::Barrier, 0x72A0C, 12.0, {72, 27, -4, 0, 67, -2, 65}},
    };
    CampOrder order;
    order.center = {6144, 6144};
    order.z = 1000;
    order.reach = 900;
    order.crates = 3;
    order.lights = 1;
    order.barriers = 4;
    order.stage = 2.0;
    order.siteRole = "hospital";
    order.faction = "minutemen";
    order.safeRear = true;
    order.vignettes = &lib;
    order.seed = 77;
    const CampPlan plan = planCamp(g, {}, {}, kit, order);
    CHECK(plan.ok);

    const CampPiece* pallet = nullptr;
    const CampPiece* crate = nullptr;
    const CampPiece* lamp = nullptr;
    bool hasClinic = false;
    int barriers = 0;
    for (const auto& p : plan.pieces) {
        if (p.form == 0xC3885) pallet = &p;
        if (p.form == 0x211F5 && !crate) crate = &p;
        if (p.form == 0x8E7C5) lamp = &p;
        if (p.form == 0x18AF95) hasClinic = true;
        if (p.role == CampRole::Barrier) ++barriers;
    }
    CHECK(pallet != nullptr && crate != nullptr && lamp != nullptr);
    CHECK(hasClinic);
    CHECK(barriers < order.barriers);  // safe rear trims military barriers
    if (pallet && crate && lamp) {
        // 2-level stacking: crate on pallet (maxZ 18 - 2), lamp on crate (maxZ 51 - 2) without negative minZ lift.
        CHECK_NEAR(crate->at.z, pallet->at.z + 18.0 - 2.0, 0.5);
        CHECK_NEAR(lamp->at.z, crate->at.z + 51.0 - 2.0, 0.5);
    }
}

TEST(camp_shuffle_bag_avoids_repeats) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> flat{};
    flat.fill(1000.0f);
    for (int cx = 0; cx < 3; ++cx)
        for (int cy = 0; cy < 3; ++cy) world->addCell(cx, cy, 0.0, flat);
    GroundMap g;
    g.world = world;

    const PieceShape cs{25, 25, 0, 0, 40, 0, 40};
    std::vector<CampItem> kit{
        {CampRole::Fire, 0x10C3B6, 0.0, {30, 30, 0, 0, 40, 0, 40}},
        {CampRole::Crate, 0x211F5, 5.0, cs},
        {CampRole::Crate, 0x211F6, 5.0, cs},
        {CampRole::Crate, 0x211F7, 5.0, cs},
        {CampRole::Crate, 0x18C1D8, 5.0, cs},
    };
    CampOrder order;
    order.center = {6144, 6144};
    order.z = 1000;
    order.reach = 900;
    order.flag = false;
    order.crates = 4;
    order.seed = 12345;
    const CampPlan plan = planCamp(g, {}, {}, kit, order);
    CHECK(plan.ok);
    std::vector<std::uint32_t> forms;
    for (const auto& p : plan.pieces)
        if (p.role == CampRole::Crate) forms.push_back(p.form);
    CHECK(forms.size() == 4);
    std::sort(forms.begin(), forms.end());
    forms.erase(std::unique(forms.begin(), forms.end()), forms.end());
    CHECK(forms.size() == 4);  // all 4 distinct crate forms drawn before repeating
}

TEST(camp_door_anchor_attraction_and_exclusion) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> flat{};
    flat.fill(1000.0f);
    for (int cx = 0; cx < 3; ++cx)
        for (int cy = 0; cy < 3; ++cy) world->addCell(cx, cy, 0.0, flat);
    GroundMap g;
    g.world = world;

    DoorAnchor door;
    door.pos = {6144, 6144};
    door.z = 1000.0;
    door.facing = 180.0;  // faces south (-Y)
    std::vector<CampItem> kit{
        {CampRole::Flag, 0x16BD74, 0.0, {24, 22, 0, 0, 217, 0, 217}},
        {CampRole::Fire, 0x10C3B6, 0.0, {30, 30, 0, 0, 40, 0, 40}},
        {CampRole::Table, 0x1820C, 3.0, {52, 24, 0, 0, 56, 0, 56}},
        {CampRole::Crate, 0x211F5, 5.0, {25, 27, 0, 0, 51, 0, 51}},
    };
    CampOrder order;
    order.center = {6144, 6144};
    order.z = 1000;
    order.reach = 900;
    order.tables = 1;
    order.crates = 3;
    order.entrance = door;
    order.seed = 99;
    const CampPlan plan = planCamp(g, {}, {}, kit, order);
    CHECK(plan.ok);
    // Core should sit in front of the south-facing door (y < door.pos.y) and clear of doorway apron.
    CHECK(plan.core.y < door.pos.y - 120.0);
    const Vec2 f = headingForward(door.facing);
    const Vec2 doorApron{door.pos.x + f.x * 75.0, door.pos.y + f.y * 75.0};
    for (const auto& p : plan.pieces) {
        CHECK(distance(p.at.pos, doorApron) >= 120.0);
    }
}

TEST(post_chicane_and_safe_rear_widening) {
    auto world = std::make_shared<WorldMap>();
    std::array<float, 33 * 33> flat{};
    flat.fill(1000.0f);
    for (int cx = 0; cx < 3; ++cx)
        for (int cy = 0; cy < 3; ++cy) world->addCell(cx, cy, 0.0, flat);
    GroundMap g;
    g.world = world;

    const PieceShape blk{64, 24, 0, 0, 64, 0, 64};
    PostOrder po;
    po.road = {true, {6144, 6144}, 0.0, 376.0, {0.0}};
    po.z = 1000.0;
    po.enemyHeading = 0.0;
    po.seed = 7;
    for (int i = 0; i < 4; ++i) po.pieces.push_back({CampRole::Block, 0x1E02, 10.0, blk});
    po.pieces.push_back({CampRole::Flag, 0x16BD74, 0.0, {24, 22, 0, 0, 217, 0, 217}});
    const PostPlan front = planPost(g, {}, {}, po);
    CHECK(front.ok);
    CHECK(front.pieceForms.size() == front.pieces.size());
    bool hasAhead = false, hasBehind = false;
    int frontBlocks = 0;
    for (std::size_t i = 0; i < front.pieces.size(); ++i) {
        if (front.pieceForms[i] == 0x1E02 && front.pieces[i].placed) {
            ++frontBlocks;
            if (front.pieces[i].pos.y > 6144.0 + 60.0) hasAhead = true;
            if (front.pieces[i].pos.y < 6144.0 - 60.0) hasBehind = true;
        }
    }
    CHECK(hasAhead && hasBehind);  // staggered 2-line S-curve chicane

    po.safeRear = true;
    const PostPlan rear = planPost(g, {}, {}, po);
    CHECK(rear.ok);
    int rearBlocks = 0;
    for (std::size_t i = 0; i < rear.pieces.size(); ++i)
        if (rear.pieceForms[i] == 0x1E02 && rear.pieces[i].placed) ++rearBlocks;
    CHECK(rearBlocks <= frontBlocks / 2 + 1);
}

// Roads walked one after the other (2026-12-11: a column walked up to each map marker off the
// road, then turned back onto the next road): where the next road doubles back from the node,
// the walk turns straight onto it; a straight run through a node is left as it is.
TEST(joined_roads_cut_the_corner_at_a_marker_off_the_road) {
    // east along y=0 to x=2000, then up to the marker 600 north of the road; the next road
    // comes back down from the marker and goes on east
    const std::vector<RoadPoint> in{{{0, 0}, 0}, {{2000, 0}, 0}, {{2000, 600}, 0}};
    const std::vector<RoadPoint> out{{{2000, 600}, 0}, {{2100, 0}, 0}, {{4000, 0}, 0}};
    const auto line = joinRoadLegs({in, out});
    double maxY = 0.0, length = 0.0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        maxY = std::max(maxY, line[i].pos.y);
        if (i > 0) length += distance(line[i - 1].pos, line[i].pos);
    }
    CHECK(maxY < 300.0);               // not up to the marker
    CHECK(length < 4000.0 + 450.0);    // about the straight road, not 4000 + 2 x 600
    CHECK(distance(line.front().pos, {0, 0}) < 1e-6);
    CHECK(distance(line.back().pos, {4000, 0}) < 1e-6);
    // straight through a node: nothing to cut
    const auto straight = joinRoadLegs({{{{0, 0}, 0}, {{2000, 0}, 0}}, {{{2000, 0}, 0}, {{4000, 0}, 0}}});
    double run = 0.0;
    for (std::size_t i = 1; i < straight.size(); ++i) run += distance(straight[i - 1].pos, straight[i].pos);
    CHECK_NEAR(run, 4000.0, 1e-6);
    CHECK(joinRoadLegs({}).empty());
}

TEST(site_anchor_loader) {
    const std::string aJson = R"({"anchors":{"faneuil_hall":{"x":6144,"y":6144,"z":1000,"facing":180,"kind":"door"}}})";
    std::unordered_map<std::string, DoorAnchor> anchors;
    ConfigReport ar;
    CHECK(loadSiteAnchors(aJson, anchors, ar));
    CHECK(ar.ok() && anchors.contains("faneuil_hall"));
    CHECK_NEAR(anchors["faneuil_hall"].facing, 180.0, 1e-9);
}

TEST(weather_visibility_and_aerial_recon) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.aerialReconChance = 0.60;
    LogisticsSim sim(g, b, 101);

    CHECK(sim.weather() == WeatherKind::Clear);
    CHECK_NEAR(sim.weatherVisibilityFactor(), 1.0, 1e-9);
    CHECK_NEAR(sim.effectiveAerialReconChance(), 0.60, 1e-9);

    sim.setWeather(WeatherKind::Overcast);
    CHECK(sim.weather() == WeatherKind::Overcast);
    CHECK_NEAR(sim.weatherVisibilityFactor(), 0.90, 1e-9);
    CHECK_NEAR(sim.effectiveAerialReconChance(), 0.54, 1e-9);

    sim.setWeather(WeatherKind::Rain);
    CHECK(sim.weather() == WeatherKind::Rain);
    CHECK_NEAR(sim.weatherVisibilityFactor(), 0.72, 1e-9);
    CHECK_NEAR(sim.effectiveAerialReconChance(), 0.432, 1e-9);

    sim.setWeather(WeatherKind::Fog);
    CHECK(sim.weather() == WeatherKind::Fog);
    CHECK_NEAR(sim.weatherVisibilityFactor(), 0.50, 1e-9);
    CHECK_NEAR(sim.effectiveAerialReconChance(), 0.30, 1e-9);

    sim.setWeather(WeatherKind::Radstorm);
    CHECK(sim.weather() == WeatherKind::Radstorm);
    CHECK_NEAR(sim.weatherVisibilityFactor(), 0.40, 1e-9);
    CHECK_NEAR(sim.effectiveAerialReconChance(), 0.24, 1e-9);

    // Effective aerial recon chance stays clamped in [0, 1].
    Balance highB = quietBalance();
    highB.aerialReconChance = 1.5;
    LogisticsSim highSim(g, highB, 7);
    CHECK_NEAR(highSim.effectiveAerialReconChance(), 1.0, 1e-9);
    highSim.setWeather(WeatherKind::Fog);
    CHECK_NEAR(highSim.effectiveAerialReconChance(), 0.75, 1e-9);

    // Brotherhood aerial recon and enemy spy detection both drop in a radstorm.
    int bosDetectedClear = 0, bosDetectedStorm = 0;
    int spyDetectedClear = 0, spyDetectedStorm = 0;
    for (std::uint64_t seed = 1; seed <= 80; ++seed) {
        auto runCheck = [&](const char* fac, WeatherKind w, const char* expectedNote) -> bool {
            RoadGraph lg = makeGraph();
            Balance lb = quietBalance();
            lb.aerialReconChance = 0.80;
            LogisticsSim lsim(lg, lb, seed);
            InfluenceZone z = raiderZone();
            z.id = "target_zone";
            z.faction = fac;
            lsim.threat().zones().push_back(z);
            lsim.threat().rebuild();
            lsim.returnTroops(30.0);
            lsim.setWeather(w);
            const auto bid = lsim.orderAssault(0, 20.0, 0.0, BattlePlan::Frontal);
            return bid && lsim.battle(*bid) && lsim.battle(*bid)->note == expectedNote;
        };
        if (runCheck("brotherhood", WeatherKind::Clear, "Their vertibirds saw us coming.")) ++bosDetectedClear;
        if (runCheck("brotherhood", WeatherKind::Radstorm, "Their vertibirds saw us coming.")) ++bosDetectedStorm;
        if (runCheck("gunners", WeatherKind::Clear, "They knew we were coming.")) ++spyDetectedClear;
        if (runCheck("gunners", WeatherKind::Radstorm, "They knew we were coming.")) ++spyDetectedStorm;
    }
    CHECK(bosDetectedClear > bosDetectedStorm);
    CHECK(spyDetectedClear > spyDetectedStorm);
}

TEST(weather_tactical_bonuses_and_spy_chance) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b, 202);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.returnTroops(120.0);

    // Stealth plan bonus table across all 5 weather states.
    const WeatherKind states[] = {WeatherKind::Clear, WeatherKind::Overcast, WeatherKind::Rain,
                                  WeatherKind::Fog, WeatherKind::Radstorm};
    const double expectedStealth[] = {0.0, 0.03, 0.08, 0.14, 0.18};
    const double expectedSpy[] = {0.0, 0.02, 0.05, 0.09, 0.12};
    const auto agent = sim.enlist(Rank::Corporal);
    const double baseRecon = sim.spyChance(SpyMission::Recon, agent);
    const double baseSabotage = sim.spyChance(SpyMission::Sabotage, agent);
    const double baseAgitate = sim.spyChance(SpyMission::Agitate, agent);
    const double baseFind = sim.spyChance(SpyMission::FindLeader, agent);
    const double baseCounter = sim.spyChance(SpyMission::CounterIntel, agent);

    for (int i = 0; i < 5; ++i) {
        sim.setWeather(states[i]);
        CHECK_NEAR(sim.weatherStealthPlanBonus(BattlePlan::NightRaid), expectedStealth[i], 1e-9);
        CHECK_NEAR(sim.weatherStealthPlanBonus(BattlePlan::Ambush), expectedStealth[i], 1e-9);
        CHECK_NEAR(sim.weatherStealthPlanBonus(BattlePlan::Frontal), 0.0, 1e-9);
        CHECK_NEAR(sim.weatherStealthPlanBonus(BattlePlan::Flank), 0.0, 1e-9);
        CHECK_NEAR(sim.weatherStealthPlanBonus(BattlePlan::Siege), 0.0, 1e-9);
        CHECK_NEAR(sim.weatherStealthPlanBonus(BattlePlan::Barrage), 0.0, 1e-9);

        CHECK_NEAR(sim.weatherSpyBonus(SpyMission::Recon), expectedSpy[i], 1e-9);
        CHECK_NEAR(sim.weatherSpyBonus(SpyMission::Sabotage), expectedSpy[i], 1e-9);
        CHECK_NEAR(sim.weatherSpyBonus(SpyMission::Agitate), expectedSpy[i], 1e-9);
        CHECK_NEAR(sim.weatherSpyBonus(SpyMission::FindLeader), expectedSpy[i], 1e-9);
        CHECK_NEAR(sim.weatherSpyBonus(SpyMission::CounterIntel), 0.0, 1e-9);

        CHECK_NEAR(sim.spyChance(SpyMission::Recon, agent), std::clamp(baseRecon + expectedSpy[i], 0.05, 0.95), 1e-9);
        CHECK_NEAR(sim.spyChance(SpyMission::Sabotage, agent), std::clamp(baseSabotage + expectedSpy[i], 0.05, 0.95), 1e-9);
        CHECK_NEAR(sim.spyChance(SpyMission::Agitate, agent), std::clamp(baseAgitate + expectedSpy[i], 0.05, 0.95), 1e-9);
        CHECK_NEAR(sim.spyChance(SpyMission::FindLeader, agent), std::clamp(baseFind + expectedSpy[i], 0.05, 0.95), 1e-9);
        CHECK_NEAR(sim.spyChance(SpyMission::CounterIntel, agent), baseCounter, 1e-9);
    }

    // Live battle planFactor: NightRaid and Ambush get the weather multiplier; Frontal does not.
    auto startPlanFactor = [&](BattlePlan plan, bool isRaid, WeatherKind w) -> double {
        RoadGraph lg = makeGraph();
        Balance lb = quietBalance();
        LogisticsSim lsim(lg, lb, 55);
        lsim.threat().zones().push_back(raiderZone());
        lsim.threat().rebuild();
        lsim.returnTroops(40.0);
        lsim.setWeather(w);
        const auto bid = isRaid ? lsim.orderRaid(0, 12.0, 0.0, plan) : lsim.orderAssault(0, 12.0, 0.0, plan);
        CHECK(bid.has_value());
        return (bid && lsim.battle(*bid)) ? lsim.battle(*bid)->planFactor : 0.0;
    };
    const double nightClear = startPlanFactor(BattlePlan::NightRaid, false, WeatherKind::Clear);
    const double nightStorm = startPlanFactor(BattlePlan::NightRaid, false, WeatherKind::Radstorm);
    CHECK_NEAR(nightStorm, nightClear * 1.18, 1e-9);

    const double ambushClear = startPlanFactor(BattlePlan::Ambush, true, WeatherKind::Clear);
    const double ambushFog = startPlanFactor(BattlePlan::Ambush, true, WeatherKind::Fog);
    CHECK_NEAR(ambushFog, ambushClear * 1.14, 1e-9);

    const double frontalClear = startPlanFactor(BattlePlan::Frontal, false, WeatherKind::Clear);
    const double frontalStorm = startPlanFactor(BattlePlan::Frontal, false, WeatherKind::Radstorm);
    CHECK_NEAR(frontalStorm, frontalClear, 1e-9);

    // forecastOrder reflects weatherStealthPlanBonus for NightRaid while leaving Frontal unchanged.
    RoadGraph fg = makeGraph();
    Balance fb = quietBalance();
    fb.fogOfWar = 0.5;
    LogisticsSim fsim(fg, fb, 77);
    InfluenceZone fz = raiderZone();
    fz.strength = 6.0;
    fsim.threat().zones().push_back(fz);
    fsim.threat().rebuild();
    fsim.returnTroops(100.0);

    bool foundMarginal = false;
    for (double mm = 8.0; mm <= 60.0; mm += 2.0) {
        fsim.setWeather(WeatherKind::Clear);
        const double fcClear = fsim.forecastOrder(LogisticsSim::OrderKind::Assault, fz.id, mm, 0.0, BattlePlan::NightRaid);
        const double frClear = fsim.forecastOrder(LogisticsSim::OrderKind::Assault, fz.id, mm, 0.0, BattlePlan::Frontal);
        fsim.setWeather(WeatherKind::Radstorm);
        const double fcStorm = fsim.forecastOrder(LogisticsSim::OrderKind::Assault, fz.id, mm, 0.0, BattlePlan::NightRaid);
        const double frStorm = fsim.forecastOrder(LogisticsSim::OrderKind::Assault, fz.id, mm, 0.0, BattlePlan::Frontal);
        CHECK_NEAR(frStorm, frClear, 1e-12);
        CHECK(fcStorm >= fcClear - 1e-12);
        if (fcClear > 0.0 && fcClear < 1.0 && fcStorm > fcClear) {
            foundMarginal = true;
            break;
        }
    }
    CHECK(foundMarginal);
}

TEST(radio_freedom_halves_command_delay) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.commandDelayHours = 1.5;
    b.battleLethality = 0.01;
    for (auto& d : b.doctrines)
        if (d.faction == "raiders") d.defense = {1.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    LogisticsSim sim(g, b, 303);
    sim.threat().zones().push_back(raiderZone());
    sim.threat().rebuild();
    sim.returnTroops(50.0);

    CHECK(!sim.radioFreedom());
    CHECK_NEAR(sim.effectiveCommandDelayHours(), 1.5, 1e-9);
    sim.setRadioFreedom(true);
    CHECK(sim.radioFreedom());
    CHECK_NEAR(sim.effectiveCommandDelayHours(), 0.75, 1e-9);

    // Without Radio Freedom: 1.5h delay misses Round 1 (1.0h) and takes effect on Round 2 (2.0h).
    sim.setRadioFreedom(false);
    const auto b1 = sim.orderAssault(0, 20.0, 0.0, BattlePlan::Frontal);
    CHECK(b1.has_value());
    CHECK(sim.orderPlan(*b1, BattlePlan::Flank));
    CHECK(sim.battle(*b1) != nullptr);
    if (const Battle* bt = sim.battle(*b1)) {
        CHECK_NEAR(bt->pendingAt, sim.now() + 1.5, 1e-9);
    }
    sim.advance(1.0);
    if (const Battle* bt = sim.battle(*b1)) {
        CHECK(bt->plan == BattlePlan::Frontal);  // order still in transit at Round 1
    }
    sim.advance(1.0);
    if (const Battle* bt = sim.battle(*b1)) {
        CHECK(bt->plan == BattlePlan::Flank);  // delivered by Round 2
    }
    CHECK(sim.orderRetreat(*b1));
    if (const Battle* bt = sim.battle(*b1)) {
        CHECK_NEAR(bt->retreatAt, sim.now() + 1.5, 1e-9);
    }
    sim.advance(1.0);
    CHECK(sim.battle(*b1) != nullptr && sim.battle(*b1)->outcome == BattleOutcome::Ongoing);
    sim.advance(1.0);
    CHECK(sim.battle(*b1) == nullptr);  // retreated on the following round

    // With Radio Freedom tuned: 0.75h delay arrives in time for Round 1 (1.0h) for both plan and retreat.
    RoadGraph g2 = makeGraph();
    LogisticsSim sim2(g2, b, 303);
    sim2.threat().zones().push_back(raiderZone());
    sim2.threat().rebuild();
    sim2.returnTroops(50.0);
    sim2.setRadioFreedom(true);
    const auto b2 = sim2.orderAssault(0, 20.0, 0.0, BattlePlan::Frontal);
    CHECK(b2.has_value());
    CHECK(sim2.orderPlan(*b2, BattlePlan::Flank));
    if (const Battle* bt = sim2.battle(*b2)) {
        CHECK_NEAR(bt->pendingAt, sim2.now() + 0.75, 1e-9);
    }
    sim2.advance(1.0);
    if (const Battle* bt = sim2.battle(*b2)) {
        CHECK(bt->plan == BattlePlan::Flank);  // delivered in time for Round 1
    }
    CHECK(sim2.orderRetreat(*b2));
    if (const Battle* bt = sim2.battle(*b2)) {
        CHECK_NEAR(bt->retreatAt, sim2.now() + 0.75, 1e-9);
    }
    // Player physically present still gets 0 delay regardless of Radio Freedom.
    CHECK(sim2.setPlayerPresent(*b2, true));
    CHECK(sim2.orderPlan(*b2, BattlePlan::Siege));
    if (const Battle* bt = sim2.battle(*b2)) {
        CHECK_NEAR(bt->pendingAt, sim2.now(), 1e-9);
    }
    sim2.advance(1.0);
    CHECK(sim2.battle(*b2) == nullptr);  // retreat executed on the very next round
}

TEST(named_soldier_3d_kills_deaths_and_context) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.spyHome = "sanctuary";
    LogisticsSim sim(g, b, 404);
    InfluenceZone zHeld = raiderZone();
    zHeld.id = "held_sector";
    zHeld.playerHeld = true;
    zHeld.garrison = 10.0;
    InfluenceZone zEnemy = gunnerZone("enemy_sector", {60000, 0});
    sim.threat().zones().push_back(zHeld);
    sim.threat().zones().push_back(zEnemy);
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary"});
    sim.returnTroops(80.0);
    CHECK(sim.addCheckpoint("bridge", 1.0, 5.0).has_value());

    // Invalid IDs fail cleanly.
    CHECK(!sim.recordSoldierKill3D(99999, "Raider", "Concord"));
    CHECK(!sim.recordSoldierDeath3D(99999, "Raider", "Concord"));

    // 3D kills award +0.35 XP each, record deeds, and promote when crossing rankXp.
    const auto pvt = sim.enlist(Rank::Private);
    sim.drainEvents();
    CHECK(sim.recordSoldierKill3D(pvt, "Raider Scum", "Lexington"));
    const Soldier* sp = sim.soldier(pvt);
    CHECK(sp != nullptr);
    if (sp) {
        CHECK_NEAR(sp->xp, 0.35, 1e-9);
        CHECK(sp->rank == Rank::Private);
        CHECK(!sp->record.empty() &&
              sp->record.back().text.find("Eliminated Raider Scum at Lexington.") != std::string::npos);
    }
    CHECK(sim.recordSoldierKill3D(pvt, "", ""));
    if (const Soldier* s = sim.soldier(pvt)) {
        CHECK_NEAR(s->xp, 0.70, 1e-9);
        CHECK(s->record.back().text.find("Eliminated an enemy.") != std::string::npos);
    }
    // Enough kills to reach Corporal (default rankXp[0] = 2.0, so keep going until promoted).
    bool promotedEvent = false;
    for (int k = 0; k < 10 && sim.soldier(pvt)->rank == Rank::Private; ++k) {
        CHECK(sim.recordSoldierKill3D(pvt, "Gunner", "Quincy"));
        for (const auto& e : sim.drainEvents()) {
            if (e.type == EventType::SoldierPromoted) promotedEvent = true;
        }
    }
    CHECK(sim.soldier(pvt)->rank >= Rank::Corporal);
    CHECK(promotedEvent);

    // 3D death marks fallen, clears standing duty/picks/spy jobs, records deed, emits SoldierFell.
    const auto garCmd = sim.enlist(Rank::Sergeant);
    const auto postCmd = sim.enlist(Rank::Corporal);
    const auto pickedSoldier = sim.enlist(Rank::Lieutenant);
    const auto spyAgent = sim.enlist(Rank::Private);
    CHECK(sim.appoint(garCmd, Duty::Garrison, "held_sector").empty());
    CHECK(sim.appoint(postCmd, Duty::Post, "bridge").empty());
    CHECK(sim.toggleOrderPick(pickedSoldier));
    CHECK(sim.sendSpy(SpyMission::Recon, 1, "", spyAgent) == spyAgent);
    CHECK(sim.spyJobs().size() == 1);

    sim.drainEvents();
    CHECK(sim.recordSoldierDeath3D(garCmd, "Super Mutant Brute", "Corvega"));
    CHECK(!sim.recordSoldierDeath3D(garCmd, "Super Mutant Brute", "Corvega"));  // already fallen
    CHECK(!sim.recordSoldierKill3D(garCmd, "Raider", "Corvega"));               // fallen cannot earn kills
    const Soldier* deadGar = sim.soldier(garCmd);
    CHECK(deadGar != nullptr && deadGar->status == 1 && deadGar->posting == 0 &&
          deadGar->duty == Duty::None && deadGar->dutyRef.empty());
    CHECK(deadGar && deadGar->record.back().text.find("Fell in action against Super Mutant Brute at Corvega.") !=
                         std::string::npos);
    CHECK(sim.onDuty(Duty::Garrison, "held_sector") == nullptr);
    bool fellEvent = false;
    for (const auto& e : sim.drainEvents()) {
        if (e.type == EventType::SoldierFell && e.note.find(deadGar->name) != std::string::npos) fellEvent = true;
    }
    CHECK(fellEvent);

    // Dying removes soldier from orderPicks and spyJobs.
    CHECK(sim.recordSoldierDeath3D(pickedSoldier, "Gunner", "Bridge"));
    CHECK(sim.orderPicks().empty());
    CHECK(sim.recordSoldierDeath3D(spyAgent, "Gunner", "Vault"));
    CHECK(sim.spyJobs().empty());

    // Context selection priority: battle posting -> garrison commander -> post commander -> free veterans.
    RoadGraph cg = makeGraph();
    LogisticsSim csim(cg, b, 505);
    csim.threat().zones().push_back(zHeld);
    csim.threat().zones().push_back(zEnemy);
    csim.threat().rebuild();
    csim.setOwnedSettlements({"sanctuary"});
    csim.returnTroops(80.0);
    CHECK(csim.addCheckpoint("bridge", 1.0, 5.0).has_value());

    const auto battleCapt = csim.enlist(Rank::Captain);
    const auto battlePvt = csim.enlist(Rank::Private);
    const auto garOfficer = csim.enlist(Rank::Sergeant);
    const auto postOfficer = csim.enlist(Rank::Corporal);
    const auto freeVet = csim.enlist(Rank::Lieutenant);
    const auto freeRookie = csim.enlist(Rank::Private);
    const auto freeXpVet = csim.enlist(Rank::Private);
    const auto fallenOne = csim.enlist(Rank::Captain);
    const auto spyOne = csim.enlist(Rank::Captain);

    CHECK(csim.recordSoldierKill3D(freeXpVet, "Raider", "Concord"));  // higher XP than freeRookie
    CHECK(csim.recordSoldierDeath3D(fallenOne, "Raider", "Concord"));
    CHECK(csim.appoint(garOfficer, Duty::Garrison, "held_sector").empty());
    CHECK(csim.appoint(postOfficer, Duty::Post, "bridge").empty());
    CHECK(csim.sendSpy(SpyMission::Recon, 1, "", spyOne) == spyOne);

    // Post battleCapt and battlePvt into an assault battle via order picks.
    CHECK(csim.toggleOrderPick(battlePvt));
    CHECK(csim.toggleOrderPick(battleCapt));
    csim.usePickedOfficers();
    const auto bid = csim.orderAssault(1, 15.0, 0.0, BattlePlan::Frontal);
    csim.clearPendingOfficers();
    CHECK(bid.has_value());

    CHECK(csim.soldiersForContext(0, "bridge", *bid, 0).empty());
    const auto picks = csim.soldiersForContext(0, "bridge", *bid, 7);
    CHECK(picks.size() == 7);
    if (picks.size() == 7) {
        // 1. Battle-posted (highest rank first): battleCapt, then battlePvt.
        CHECK(picks[0] == battleCapt);
        CHECK(picks[1] == battlePvt);
        // 2. Garrison commander of zone 0.
        CHECK(picks[2] == garOfficer);
        // 3. Post commander of "bridge".
        CHECK(picks[3] == postOfficer);
        // 4. Free line veterans (highest rank, then highest XP, then lowest id).
        CHECK(picks[4] == freeVet);
        CHECK(picks[5] == freeXpVet);
        CHECK(picks[6] == freeRookie);
    }
    // Fallen soldiers and spy agents are never included.
    for (std::uint32_t id : picks) {
        CHECK(id != fallenOne);
        CHECK(id != spyOne);
    }
    // Cap is respected.
    CHECK(csim.soldiersForContext(0, "bridge", *bid, 2).size() == 2);
}

// A named soldier keeps the clothes he was first placed in (2026-12-11: they were rolled
// again from the outfit's levelled lists every time he was placed); kept in the save.
TEST(named_soldier_keeps_his_clothes) {
    RoadGraph g = makeGraph();
    Balance b;
    LogisticsSim sim(g, b, 78);
    const std::uint32_t id = sim.enlist(Rank::Private);
    const std::uint32_t other = sim.enlist(Rank::Private);
    CHECK(sim.soldierOutfit(id).empty());
    CHECK(sim.setSoldierOutfit(id, {0x0012A220u, 0u, 0x0100090Eu, 0x0012A220u}));  // no zeros, no repeats
    CHECK((sim.soldierOutfit(id) == std::vector<std::uint32_t>{0x0012A220u, 0x0100090Eu}));
    CHECK(sim.soldierOutfit(other).empty());
    CHECK(!sim.setSoldierOutfit(999999, {1u}));
    std::vector<std::uint32_t> many;
    for (std::uint32_t f = 1; f <= 40; ++f) many.push_back(f);
    CHECK(sim.setSoldierOutfit(other, many));
    CHECK(sim.soldierOutfit(other).size() == 32);
    ByteWriter w;
    sim.save(w);
    LogisticsSim back(g, b, 1);
    ByteReader r(w.data());
    CHECK(back.load(r));
    CHECK(back.soldierOutfit(id) == sim.soldierOutfit(id));
    CHECK(back.soldierOutfit(other) == sim.soldierOutfit(other));
    CHECK(back.setSoldierOutfit(id, {}));  // forgotten: dressed again next time
    CHECK(back.soldierOutfit(id).empty());
}

TEST(named_soldier_keeps_one_face) {
    RoadGraph g = makeGraph();
    Balance b;
    b.firstNames = {"Rosa", "Walter"};
    b.lastNames = {"Nash"};
    b.femaleNames = {"Rosa"};
    LogisticsSim sim(g, b, 77);
    std::vector<std::uint32_t> ids;
    for (int i = 0; i < 30; ++i) ids.push_back(sim.enlist(Rank::Private));
    std::map<std::uint32_t, int> wearers;
    int men = 0, women = 0;
    for (const auto id : ids) {
        const Soldier* s = sim.soldier(id);
        CHECK(s != nullptr);
        if (!s) continue;
        const bool female = b.nameIsFemale(s->name);
        const std::uint32_t face = sim.soldierFace(id);
        const auto& list = female ? b.soldierFacesFemale : b.soldierFacesMale;
        CHECK(std::find(list.begin(), list.end(), face) != list.end());  // a face of his own sex
        CHECK(sim.soldierFace(id) == face);                               // the same every time
        ++wearers[face];
        (female ? women : men)++;
    }
    // the faces are shared out evenly: no face worn by two while another is worn by none
    auto evenly = [&](const std::vector<std::uint32_t>& list, int people) {
        const int most = (people + static_cast<int>(list.size()) - 1) / static_cast<int>(list.size());
        for (const auto f : list) CHECK(wearers[f] <= most);
    };
    evenly(b.soldierFacesMale, men);
    evenly(b.soldierFacesFemale, women);
    CHECK(sim.soldierFace(999999) == 0u);
    // kept in the save
    ByteWriter w;
    sim.save(w);
    LogisticsSim back(g, b, 1);
    ByteReader r(w.data());
    CHECK(back.load(r));
    for (const auto id : ids) CHECK(back.soldier(id) && back.soldier(id)->face == sim.soldier(id)->face);
    // faces from balance.json
    Balance c;
    ConfigReport rep;
    CHECK(loadBalance(R"({"soldierFacesMale": ["0x001BF0AE"], "soldierFacesFemale": []})", c, rep));
    CHECK(c.soldierFacesMale.size() == 1 && c.soldierFacesMale[0] == 0x1BF0AEu);
    CHECK(c.soldierFacesFemale.size() == 6);  // an empty list keeps the default
}

TEST(load_flags_config_validation) {
    const std::string validJson = R"({
      "cleanBase": "0x000F15C4",
      "flags": [
        {
          "ref": "0x00012345",
          "origBase": "0x00023456",
          "pos": [100.5, -200.25, 300.0],
          "rot": [1.0, 2.0, 90.0],
          "scale": 1.25,
          "siteId": "concord",
          "zoneId": "concord_zone",
          "cellEdid": "Wilderness",
          "cellForm": "0x0000DD00",
          "interior": false,
          "swap": true
        },
        {
          "ref": "0x00000000",
          "cleanForm": "0x0016BD74",
          "x": 500.0,
          "y": 600.0,
          "z": 700.0,
          "rx": 0.0,
          "ry": 0.0,
          "rz": 180.0,
          "scale": -2.0,
          "siteId": "castle",
          "zoneId": "castle_zone",
          "interior": true,
          "swap": false
        }
      ]
    })";
    std::vector<FlagSwapEntry> entries;
    ConfigReport rep;
    CHECK(loadFlags(validJson, entries, rep));
    CHECK(rep.ok());
    CHECK(entries.size() == 2);
    if (entries.size() == 2) {
        CHECK(entries[0].ref == 0x00012345u);
        CHECK(entries[0].origBase == 0x00023456u);
        CHECK(entries[0].cleanForm == 0x000F15C4u);
        CHECK_NEAR(entries[0].x, 100.5, 1e-9);
        CHECK_NEAR(entries[0].y, -200.25, 1e-9);
        CHECK_NEAR(entries[0].z, 300.0, 1e-9);
        CHECK_NEAR(entries[0].rz, 90.0, 1e-9);
        CHECK_NEAR(entries[0].scale, 1.25, 1e-9);
        CHECK(entries[0].siteId == "concord" && entries[0].zoneId == "concord_zone");
        CHECK(entries[0].cellEdid == "Wilderness" && entries[0].cellForm == 0x0000DD00u);
        CHECK(!entries[0].interior && entries[0].swap);

        CHECK(entries[1].ref == 0u);
        CHECK(entries[1].cleanForm == 0x0016BD74u);
        CHECK_NEAR(entries[1].x, 500.0, 1e-9);
        CHECK_NEAR(entries[1].y, 600.0, 1e-9);
        CHECK_NEAR(entries[1].z, 700.0, 1e-9);
        CHECK_NEAR(entries[1].rz, 180.0, 1e-9);
        CHECK_NEAR(entries[1].scale, 1.0, 1e-9);  // non-positive scale clamped to 1.0
        CHECK(entries[1].interior && !entries[1].swap);
    }

    // Rejects all three forbidden BoS logo FormIDs, zero ref on swap, and invalid cleanForm.
    const std::string badEntriesJson = R"({
      "flags": [
        {"ref": "0x00011111", "cleanForm": "0x0017FE26", "swap": true},
        {"ref": "0x00011112", "cleanForm": "0x0017FE2C", "swap": true},
        {"ref": "0x00011113", "cleanForm": "0x000E0F8C", "swap": true},
        {"ref": "0x00000000", "cleanForm": "0x000F15C4", "swap": true},
        {"ref": "0x00011114", "cleanForm": "0x00000000", "swap": true},
        {"ref": "0x00011115", "cleanForm": "0x000F15C4", "swap": true}
      ]
    })";
    entries.clear();
    ConfigReport badRep;
    CHECK(loadFlags(badEntriesJson, entries, badRep));
    CHECK(!badRep.ok());
    CHECK(badRep.errors.size() == 5);
    CHECK(entries.size() == 1 && entries[0].ref == 0x00011115u);

    // Rejects forbidden BoS FormID in top-level cleanBase too.
    const std::string badBaseJson = R"({
      "cleanBase": "0x0017FE26",
      "flags": [{"ref": "0x00011116", "swap": true}]
    })";
    entries.clear();
    ConfigReport baseRep;
    CHECK(loadFlags(badBaseJson, entries, baseRep));
    CHECK(!baseRep.ok());
    CHECK(entries.empty());

    // Invalid top-level shape returns false.
    ConfigReport shapeRep;
    CHECK(!loadFlags(R"({"notFlags": []})", entries, shapeRep));
    CHECK(!shapeRep.ok());
}

// A precombined flag is covered, never disabled: a cover names no ref and swaps nothing;
// "dress" (our clean material swap) and coverOf are read; the swap's FormID is in balance.
TEST(flag_covers_never_touch_the_game_ref) {
    const std::string json = R"({
      "flags": [
        {"ref": "0x00000000", "origBase": "0x00017FE29", "cleanForm": "0x00017FE29", "x": 1, "y": 2,
         "z": 3, "swap": false, "cover": true, "coverOf": "0x000ABCDE", "dress": true},
        {"ref": "0x00011117", "origBase": "0x00017FE31", "cleanForm": "0x00017FE31", "swap": true,
         "dress": true},
        {"ref": "0x00011118", "cleanForm": "0x0001CBA6", "swap": false, "cover": true},
        {"ref": "0x00000000", "cleanForm": "0x0001CBA6", "swap": true, "cover": true}
      ]
    })";
    std::vector<FlagSwapEntry> entries;
    ConfigReport rep;
    CHECK(loadFlags(json, entries, rep));
    CHECK(rep.errors.size() == 2);  // a cover with a ref, a cover that swaps
    CHECK(entries.size() == 2);
    if (entries.size() == 2) {
        CHECK(entries[0].cover && entries[0].dress && !entries[0].swap && entries[0].ref == 0u);
        CHECK(entries[0].coverOf == 0x000ABCDEu && entries[0].cleanForm == 0x00017FE29u);
        CHECK(!entries[1].cover && entries[1].dress && entries[1].swap && entries[1].ref == 0x00011117u);
    }
    Balance b;
    CHECK(b.cleanFlagSwap == 0x0000BE77u);
    ConfigReport brep;
    CHECK(loadBalance(R"({"cleanFlagSwap": "0x0100B700"})", b, brep));
    CHECK(b.cleanFlagSwap == 0x0000B700u);  // the load order byte is dropped
    // the restoration crew's NPCs: none by default (the plain soldier), local ids when given
    CHECK(b.crewCarpenter == 0u && b.crewLabourer == 0u && b.crewForeman == 0u);
    CHECK(loadBalance(R"({"crewCarpenter": "0x0100D001", "crewLabourer": "0x0000D002", "crewForeman": "0x0300D003"})", b, brep));
    CHECK(b.crewCarpenter == 0x0000D001u && b.crewLabourer == 0x0000D002u && b.crewForeman == 0x0000D003u);
}

TEST(load_interior_anchors_config_validation) {
    const std::string validJson = R"({
      "anchors": [
        {
          "id": "corvega_assembly",
          "zoneId": "corvega",
          "cellEdid": "CorvegaAssemblyPlant01",
          "cellForm": "0x00018E3C",
          "locationForm": "0x00018E3D",
          "pos": [120.0, -45.5, 16.0],
          "heading": 135.0,
          "clearRadius": 240.0
        },
        {
          "id": "quincy_ruins_int",
          "zoneId": "quincy",
          "locationForm": "0x00099999",
          "x": -300.0,
          "y": 420.0,
          "z": 64.0
        }
      ]
    })";
    std::vector<InteriorCampAnchor> anchors;
    ConfigReport rep;
    CHECK(loadInteriorAnchors(validJson, anchors, rep));
    CHECK(rep.ok());
    CHECK(anchors.size() == 2);
    if (anchors.size() == 2) {
        CHECK(anchors[0].id == "corvega_assembly" && anchors[0].zoneId == "corvega");
        CHECK(anchors[0].cellEdid == "CorvegaAssemblyPlant01");
        CHECK(anchors[0].cellForm == 0x00018E3Cu && anchors[0].locationForm == 0x00018E3Du);
        CHECK_NEAR(anchors[0].x, 120.0, 1e-9);
        CHECK_NEAR(anchors[0].y, -45.5, 1e-9);
        CHECK_NEAR(anchors[0].z, 16.0, 1e-9);
        CHECK_NEAR(anchors[0].heading, 135.0, 1e-9);
        CHECK_NEAR(anchors[0].clearRadius, 240.0, 1e-9);

        CHECK(anchors[1].id == "quincy_ruins_int" && anchors[1].cellForm == 0u &&
              anchors[1].locationForm == 0x00099999u);
        CHECK_NEAR(anchors[1].x, -300.0, 1e-9);
        CHECK_NEAR(anchors[1].y, 420.0, 1e-9);
        CHECK_NEAR(anchors[1].z, 64.0, 1e-9);
        CHECK_NEAR(anchors[1].clearRadius, 180.0, 1e-9);
    }

    // Bad entries are skipped and reported while valid entries still load.
    const std::string mixedJson = R"({
      "anchors": [
        42,
        {"id": "", "cellForm": "0x00011111", "x": 0, "y": 0, "z": 0},
        {"id": "no_forms", "x": 0, "y": 0, "z": 0},
        {"id": "no_coords", "cellForm": "0x00011111"},
        {"id": "bad_radius", "cellForm": "0x00011111", "x": 1, "y": 2, "z": 3, "clearRadius": 0},
        {"id": "good_anchor", "cellForm": "0x00022222", "x": 10, "y": 20, "z": 30}
      ]
    })";
    anchors.clear();
    ConfigReport badRep;
    CHECK(loadInteriorAnchors(mixedJson, anchors, badRep));
    CHECK(!badRep.ok());
    CHECK(badRep.errors.size() == 5);
    CHECK(anchors.size() == 1 && anchors[0].id == "good_anchor");

    // Invalid top-level shape returns false.
    ConfigReport shapeRep;
    CHECK(!loadInteriorAnchors(R"({"anchors": {}})", anchors, shapeRep));
    CHECK(!shapeRep.ok());
}

TEST(agent_friendly_fire_kills_agent_and_hurts_battle_morale) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.spyHome = "sanctuary";
    LogisticsSim sim(g, b, 601);
    sim.threat().zones().push_back(gunnerZone("enemy_sector", {60000, 0}));
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary"});
    sim.returnTroops(60.0);

    const auto agentId = sim.enlist(Rank::Corporal);
    const auto otherId = sim.enlist(Rank::Private);
    CHECK(sim.sendSpy(SpyMission::Recon, 0, "", agentId) == agentId);
    CHECK(sim.spyJobs().size() == 1);
    const Soldier* agentBefore = sim.soldier(agentId);
    CHECK(agentBefore != nullptr);
    const std::string agentName = agentBefore ? agentBefore->name : std::string();

    const auto bid = sim.orderAssault(0, 15.0, 0.0, BattlePlan::Frontal);
    CHECK(bid.has_value());
    const Battle* btBefore = sim.battle(*bid);
    CHECK(btBefore != nullptr);
    const double moraleBefore = btBefore ? btBefore->morale : 0.0;
    CHECK(moraleBefore >= 10.0);

    sim.drainEvents();
    CHECK(sim.agentFellByFriendlyFire(agentName, *bid));

    const Soldier* agentAfter = sim.soldier(agentId);
    CHECK(agentAfter != nullptr && agentAfter->status == 1 && agentAfter->posting == 0 &&
          agentAfter->duty == Duty::None && agentAfter->dutyRef.empty());
    CHECK(agentAfter && !agentAfter->record.empty() &&
          agentAfter->record.back().text.find("friendly fire") != std::string::npos);
    CHECK(sim.spyJobs().empty());

    const Battle* btAfter = sim.battle(*bid);
    CHECK(btAfter != nullptr);
    if (btAfter) {
        CHECK_NEAR(btAfter->morale, std::max(0.0, moraleBefore - 10.0), 1e-9);
    }

    bool friendlyFireEvent = false;
    for (const auto& e : sim.drainEvents()) {
        if (e.type == EventType::SoldierFell && e.flag && e.battle == *bid &&
            e.note.find(agentName) != std::string::npos) {
            friendlyFireEvent = true;
        }
    }
    CHECK(friendlyFireEvent);

    // Calling again on the same fallen agent returns false and leaves battle morale unchanged.
    CHECK(!sim.agentFellByFriendlyFire(agentName, *bid));
    if (const Battle* btRepeat = sim.battle(*bid)) {
        CHECK_NEAR(btRepeat->morale, std::max(0.0, moraleBefore - 10.0), 1e-9);
    }
    CHECK(!sim.agentFellByFriendlyFire("Unknown Agent", *bid));

    // Enemy kill via agentFell keeps flag == false.
    const std::string otherName = sim.soldier(otherId) ? sim.soldier(otherId)->name : std::string();
    sim.drainEvents();
    CHECK(sim.agentFell(otherName));
    bool enemyKillEvent = false;
    for (const auto& e : sim.drainEvents()) {
        if (e.type == EventType::SoldierFell && !e.flag && e.note.find(otherName) != std::string::npos) {
            enemyKillEvent = true;
        }
    }
    CHECK(enemyKillEvent);
}

TEST(arsenal_direct_deposit_credits_kits_and_supplies) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b, 602);
    const double w0 = sim.weapons();
    const double s0 = sim.supplies();

    CHECK(!sim.recordArsenalDeposit(CargoCategory::Weapons, 0));
    CHECK(!sim.recordArsenalDeposit(CargoCategory::Ammo, 0));
    CHECK(!sim.recordArsenalDeposit(CargoCategory::Aid, 0));
    CHECK_NEAR(sim.weapons(), w0, 1e-9);
    CHECK_NEAR(sim.supplies(), s0, 1e-9);

    // Weapons credit +1 kit each.
    CHECK(sim.recordArsenalDeposit(CargoCategory::Weapons, 4));
    CHECK_NEAR(sim.weapons(), w0 + 4.0, 1e-9);
    CHECK_NEAR(sim.supplies(), s0, 1e-9);

    // Ammo credits 1 supply per 20 rounds.
    CHECK(sim.recordArsenalDeposit(CargoCategory::Ammo, 20));
    CHECK_NEAR(sim.weapons(), w0 + 4.0, 1e-9);
    CHECK_NEAR(sim.supplies(), s0 + 1.0, 1e-9);

    // Aid credits +2 supplies each.
    CHECK(sim.recordArsenalDeposit(CargoCategory::Aid, 3));
    CHECK_NEAR(sim.weapons(), w0 + 4.0, 1e-9);
    CHECK_NEAR(sim.supplies(), s0 + 7.0, 1e-9);

    // Materials and Armor do not credit arsenal kits or supplies.
    CHECK(!sim.recordArsenalDeposit(CargoCategory::Materials, 100));
    CHECK(!sim.recordArsenalDeposit(CargoCategory::Armor, 12));
    CHECK_NEAR(sim.weapons(), w0 + 4.0, 1e-9);
    CHECK_NEAR(sim.supplies(), s0 + 7.0, 1e-9);

    // Single-transfer clamp caps extreme counts at 10000.
    CHECK(sim.recordArsenalDeposit(CargoCategory::Weapons, 25000));
    CHECK_NEAR(sim.weapons(), w0 + 10004.0, 1e-9);
}

TEST(location_cleared_instant_event_empties_lair_and_zone) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b, 603);
    sim.threat().zones().push_back(raiderZone());
    InfluenceZone locZone;
    locZone.id = "hospital_ghouls";
    locZone.faction = "ghouls";
    locZone.center = {40000, 40000};
    locZone.radius = 5000.0;
    locZone.strength = 3.0;
    locZone.location = "Fallout4.esm|0x00012345";
    sim.threat().zones().push_back(locZone);
    sim.threat().rebuild();

    CHECK(!sim.threat().zones()[0].vacant);
    CHECK(!sim.threat().zones()[1].vacant);

    // First clear via lairEmptied marks vacant; second call (e.g. periodic scan) is idempotent.
    CHECK(sim.lairEmptied("lair"));
    CHECK(sim.threat().zones()[0].vacant && !sim.threat().zones()[0].playerHeld);
    CHECK(!sim.lairEmptied("lair"));
    CHECK(!sim.zoneEmptied(0));

    // First clear via zoneEmptied marks vacant; second call is idempotent.
    CHECK(sim.zoneEmptied(1));
    CHECK(sim.threat().zones()[1].vacant && !sim.threat().zones()[1].playerHeld);
    CHECK(!sim.zoneEmptied(1));

    CHECK((sim.vacantZones() == std::vector<int>{0, 1}));
    CHECK((sim.vacantLairs() == std::vector<std::string>{"lair"}));
}

TEST(workshop_sync_updates_owned_defense_happiness_and_artillery) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.artilleryNode = "sanctuary";
    b.artilleryMinRange = 2000.0;
    b.artilleryRange = 50000.0;
    LogisticsSim sim(g, b, 604);

    sim.setOwnedSettlements({"sanctuary", "depot"});
    CHECK(sim.ownedSettlements().size() == 2);

    CHECK(sim.setSettlementDefense("depot", 42.5, 14.0));
    CHECK(sim.setSettlementHappiness("depot", 84.0));
    const SettlementState* st = sim.settlement("depot");
    CHECK(st != nullptr);
    if (st) {
        CHECK_NEAR(st->defenseRating, 42.5, 1e-9);
        CHECK_NEAR(st->settlers, 14.0, 1e-9);
        CHECK_NEAR(st->happiness, 84.0, 1e-9);
    }
    CHECK(!sim.setSettlementDefense("unknown_node", 10.0, 5.0));
    CHECK(!sim.setSettlementHappiness("unknown_node", 50.0));

    // Clamping preserves valid bounds.
    CHECK(sim.setSettlementDefense("depot", -3.0, -1.0));
    CHECK(sim.setSettlementHappiness("depot", 130.0));
    if (const SettlementState* st2 = sim.settlement("depot")) {
        CHECK_NEAR(st2->defenseRating, 0.0, 1e-9);
        CHECK_NEAR(st2->settlers, 0.0, 1e-9);
        CHECK_NEAR(st2->happiness, 100.0, 1e-9);
    }

    // Enabling artillery and syncing a settlement battery gives coverage; gun destruction clears it.
    sim.setArtillery(true);
    sim.setSettlementArtillery("depot", true);
    CHECK(sim.artilleryBatteries().size() == 1 && sim.artilleryBatteries()[0].node == "depot");
    CHECK(sim.artilleryCovers({70000, 0}));

    sim.setSettlementArtillery("depot", false);
    CHECK(sim.artilleryBatteries().empty());
    CHECK(!sim.artilleryCovers({70000, 0}));

    // Re-adding the gun restores coverage; disabling artillery globally clears coverage and status.
    sim.setSettlementArtillery("depot", true);
    CHECK(sim.artilleryCovers({70000, 0}));
    sim.setArtillery(false);
    CHECK(!sim.artilleryCovers({70000, 0}));
    CHECK(!sim.artilleryCovers({10000, 0}));
    CHECK(sim.gunStatus() == LogisticsSim::GunStatus::None);

    // Losing ownership prunes the settlement and its auxiliary battery.
    sim.setArtillery(true);
    sim.setOwnedSettlements({"sanctuary"});
    CHECK(sim.ownedSettlements().size() == 1);
    CHECK(sim.artilleryBatteries().empty());
}

TEST(world_bin_v1_compat_and_version_check) {
    auto buildV1 = [](std::uint32_t version) {
        std::string b = "DPLW";
        auto put = [&](auto v) { b.append(reinterpret_cast<const char*>(&v), sizeof(v)); };
        put(version);
        put(200.0f);            // default water
        put(std::uint32_t{1});  // cells
        put(std::uint32_t{1});  // floors
        put(std::uint32_t{0});  // obstacles
        put(std::uint32_t{0});  // roads
        // cell (0, 0): flat terrain at Z = 1000
        put(std::int16_t{0});
        put(std::int16_t{0});
        put(200.0f);
        put(1000.0f);
        for (int i = 0; i < 33 * 33; ++i) put(std::uint16_t{0});
        // floor slab at (1000, 1000), zMin = 1200, tall = 40 -> top 1240
        put(1000.0f);
        put(1000.0f);
        put(1200.0f);
        put(std::uint16_t{120});
        put(std::uint16_t{120});
        put(std::uint16_t{40});
        put(std::uint16_t{0});
        return b;
    };

    WorldMap w1;
    ConfigReport rep1;
    CHECK(loadWorld(buildV1(1), w1, rep1) && rep1.ok());
    CHECK(w1.cellCount() == 1 && w1.floorCount() == 1 && w1.rooftopCount() == 0);
    CHECK(w1.rooftopsNear({1000.0, 1000.0}, 2000.0).empty());
    CHECK_NEAR(*w1.groundAt({1000.0, 1000.0}, 1300.0), 1240.0, 1e-3);
    CHECK_NEAR(*w1.groundAt({2000.0, 2000.0}, 1300.0), 1000.0, 1e-3);

    // Unsupported version fails cleanly.
    WorldMap wBad;
    ConfigReport repBad;
    CHECK(!loadWorld(buildV1(3), wBad, repBad) && wBad.empty() && !repBad.ok());
}

TEST(world_bin_v2_rooftops_index_and_ground_isolation) {
    std::string b = "DPLW";
    auto put = [&](auto v) { b.append(reinterpret_cast<const char*>(&v), sizeof(v)); };
    auto putShape = [&](float x, float y, float z, std::uint16_t hx, std::uint16_t hy, std::uint16_t tall,
                        std::uint16_t heading100) {
        put(x);
        put(y);
        put(z);
        put(hx);
        put(hy);
        put(tall);
        put(heading100);
    };
    put(std::uint32_t{2});  // version 2
    put(200.0f);            // default water
    put(std::uint32_t{1});  // cells
    put(std::uint32_t{1});  // floors
    put(std::uint32_t{0});  // obstacles
    put(std::uint32_t{0});  // roads
    // cell (0, 0): flat terrain at Z = 1000
    put(std::int16_t{0});
    put(std::int16_t{0});
    put(200.0f);
    put(1000.0f);
    for (int i = 0; i < 33 * 33; ++i) put(std::uint16_t{0});
    // One ground floor slab at (1000, 1000), top = 1120
    putShape(1000.0f, 1000.0f, 1100.0f, 100, 100, 20, 0);
    // Rooftops section: 3 rooftops
    put(std::uint32_t{3});
    // Rooftop 0: directly over the floor slab at (1000, 1000), zMin=1500, tall=300 -> top 1800, heading 45 deg
    putShape(1000.0f, 1000.0f, 1500.0f, 200, 150, 300, 4500);
    // Rooftop 1: large multi-bucket rooftop centered at (1100, 1000), spanning bucket boundaries
    putShape(1100.0f, 1000.0f, 1600.0f, 600, 600, 250, 9000);
    // Rooftop 2: far away at (3600, 3600)
    putShape(3600.0f, 3600.0f, 1700.0f, 100, 100, 200, 0);

    WorldMap w;
    ConfigReport rep;
    CHECK(loadWorld(b, w, rep) && rep.ok());
    CHECK(w.cellCount() == 1 && w.floorCount() == 1 && w.rooftopCount() == 3);

    // Spatial query finds the two nearby rooftops (deduplicated across buckets) and excludes the far one.
    const auto near = w.rooftopsNear({1000.0, 1000.0}, 200.0);
    CHECK(near.size() == 2);
    bool found0 = false, found1 = false, foundFar = false;
    for (const Footprint* fp : near) {
        if (std::abs(fp->center.x - 1000.0) < 1e-3 && std::abs(fp->center.y - 1000.0) < 1e-3) {
            found0 = true;
            CHECK_NEAR(fp->halfX, 200.0, 1e-6);
            CHECK_NEAR(fp->halfY, 150.0, 1e-6);
            CHECK_NEAR(fp->heading, 45.0, 1e-6);
            CHECK_NEAR(fp->zMin, 1500.0, 1e-6);
            CHECK_NEAR(fp->zMax, 1800.0, 1e-6);
        }
        if (std::abs(fp->center.x - 1100.0) < 1e-3 && std::abs(fp->center.y - 1000.0) < 1e-3) found1 = true;
        if (std::abs(fp->center.x - 3600.0) < 1e-3) foundFar = true;
    }
    CHECK(found0 && found1 && !foundFar);

    // Far query finds only Rooftop 2.
    const auto farHits = w.rooftopsNear({3600.0, 3600.0}, 50.0);
    CHECK(farHits.size() == 1 && std::abs(farHits[0]->center.x - 3600.0) < 1e-3);

    // CRITICAL: groundAt and onSurface completely ignore rooftops.
    CHECK_NEAR(*w.groundAt({1000.0, 1000.0}, 1850.0), 1120.0, 1e-3);  // slab top, not rooftop 1800
    CHECK_NEAR(*w.groundAt({1400.0, 1000.0}, 1900.0), 1000.0, 1e-3);  // bare land under rooftop 1, not 1850
    CHECK(!w.onSurface({1000.0, 1000.0}, 1800.0, 20.0).value_or(true));
    CHECK(!w.onSurface({1400.0, 1000.0}, 1850.0, 20.0).value_or(true));

    // Truncated v2 rooftop payload fails cleanly and clears out.
    WorldMap cut;
    ConfigReport cutRep;
    CHECK(!loadWorld(std::string_view(b).substr(0, b.size() - 4), cut, cutRep));
    CHECK(cut.empty() && cut.rooftopCount() == 0 && !cutRep.ok());
}

TEST(our_relief_populates_active_battle_id) {
    // 1. SettlementDefense: relief arriving during an ongoing settlement defense sets e.battle == battleId.
    {
        RoadGraph g = makeGraph();
        Balance b = quietBalance();
        b.ourReliefSpeed = 200000.0;
        LogisticsSim sim(g, b, 701);
        sim.threat().zones().push_back(gunnerZone("gunners_here", {40000, -20000}));
        sim.threat().rebuild();
        sim.setOwnedSettlements({"sanctuary", "depot"});
        sim.setSettlementDefense("depot", 40.0, 12.0);
        sim.returnTroops(30.0);
        CHECK_NEAR(sim.assignSettlementGarrison("depot", 12.0), 12.0, 1e-9);

        CHECK(sim.attackSettlement("depot"));
        sim.advance(b.zoneHoldHours + 0.1);

        std::uint32_t settlementBattleId = 0;
        for (const auto& bt : sim.battles()) {
            if (bt.kind == BattleKind::SettlementDefense && bt.outcome == BattleOutcome::Ongoing &&
                bt.node == g.find("depot")) {
                settlementBattleId = bt.id;
                break;
            }
        }
        CHECK(settlementBattleId != 0);

        sim.drainEvents();
        CHECK(sim.sendRelief(1, "depot", 6.0, -1) != 0);
        bool sawRelief = false;
        std::uint32_t eventBattleId = 0;
        NodeIndex eventNode = kInvalidNode;
        for (int step = 0; step < 8 && !sawRelief; ++step) {
            sim.advance(0.25);
            for (const auto& e : sim.drainEvents()) {
                if (e.type == EventType::OurRelief && e.flag) {
                    sawRelief = true;
                    eventBattleId = e.battle;
                    eventNode = e.node;
                }
            }
        }
        CHECK(sawRelief);
        CHECK(eventNode == g.find("depot"));
        CHECK(eventBattleId == settlementBattleId);
    }

    // 2. ZoneDefense: relief arriving during an ongoing zone defense sets e.battle == battleId.
    {
        RoadGraph g = makeGraph();
        Balance b = quietBalance();
        b.ourReliefSpeed = 200000.0;
        LogisticsSim sim(g, b, 702);
        sim.threat().zones().push_back(raiderZone());
        sim.threat().rebuild();
        sim.setOwnedSettlements({"sanctuary", "depot"});
        sim.returnTroops(30.0);
        CHECK(sim.lairCleared("lair"));
        CHECK_NEAR(sim.assignGarrison(0, 12.0), 12.0, 1e-9);

        CHECK(sim.lairRespawned("lair"));
        sim.advance(b.zoneHoldHours + 0.1);

        std::uint32_t zoneBattleId = 0;
        for (const auto& bt : sim.battles()) {
            if (bt.kind == BattleKind::ZoneDefense && bt.outcome == BattleOutcome::Ongoing && bt.zone == 0) {
                zoneBattleId = bt.id;
                break;
            }
        }
        CHECK(zoneBattleId != 0);

        sim.drainEvents();
        CHECK(sim.sendRelief(2, "bridge_raiders", 6.0, -1) != 0);
        bool sawRelief = false;
        std::uint32_t eventBattleId = 0;
        int eventZone = -1;
        for (int step = 0; step < 8 && !sawRelief; ++step) {
            sim.advance(0.25);
            for (const auto& e : sim.drainEvents()) {
                if (e.type == EventType::OurRelief && e.flag) {
                    sawRelief = true;
                    eventBattleId = e.battle;
                    eventZone = e.zone;
                }
            }
        }
        CHECK(sawRelief);
        CHECK(eventZone == 0);
        CHECK(eventBattleId == zoneBattleId);
    }
}

TEST(agent_face_by_sex_and_name) {
    Balance b;
    b.femaleNames = {"Rosa", "Ada"};
    // A woman's name gets one of the women's faces, a man's one of the men's.
    const std::uint32_t rosa = b.agentFaceFor("gunners", "Rosa Delgado");
    const std::uint32_t walt = b.agentFaceFor("gunners", "Walter Nash");
    const auto& g = b.agentFaces.front();
    CHECK(std::find(g.female.begin(), g.female.end(), rosa) != g.female.end());
    CHECK(std::find(g.male.begin(), g.male.end(), walt) != g.male.end());
    // The same agent always the same face; a faction without faces: none (levelled list).
    CHECK(b.agentFaceFor("gunners", "Rosa Delgado") == rosa);
    CHECK(b.agentFaceFor("raiders", "Rosa Delgado") == 0);
    // Different women do not all share one face.
    std::set<std::uint32_t> faces;
    for (const char* n : {"Ada Brooks", "Ada Cole", "Rosa Ames", "Rosa Bell", "Ada Dunn", "Rosa Hart", "Ada Kent"})
        faces.insert(b.agentFaceFor("gunners", n));
    CHECK(faces.size() >= 2);
    // balance.json can give another faction its faces.
    ConfigReport rep;
    CHECK(loadBalance(R"({"agentFaces": {"raiders": {"female": ["0x1234"], "male": ["0x5678"]}}})", b, rep));
    CHECK(b.agentFaceFor("raiders", "Walter Nash") == 0x5678);
    CHECK(b.agentFaceFor("raiders", "Rosa Delgado") == 0x1234);
    CHECK(b.agentFaceFor("gunners", "Walter Nash") == walt);
}

// Men placed by the DLL in one call per group only when balance.json turns it on.
TEST(native_actor_spawn_switch) {
    Balance b;
    CHECK(!b.nativeActorSpawn);
    ConfigReport rep;
    CHECK(loadBalance(R"({"nativeActorSpawn": true})", b, rep));
    CHECK(b.nativeActorSpawn);
}

// Convoys the simulation sends by itself (shell runs, quartermaster runs, C.H.A.S.E.
// construction convoys) do not set out with nobody to guard them on a dangerous road
// (seen 2026-11-27: shell runs went alone, were raided at 3-16% and sent again at once);
// they wait autoConvoyRetryHours, and take escort men from the reserve when there are any.
// The player's own convoys go as he sends them.
TEST(auto_convoys_wait_for_an_escort_on_dangerous_roads) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.riskAversion = 0.0;  // the straight road, over the raiders' bridge
    b.artilleryNode = "sanctuary";
    b.arsenalHoursPerShell = 1e6;  // no shells made meanwhile
    b.batterySelfHoursPerShell = 0.0;
    auto withRaiders = [&](LogisticsSim& s) {
        s.threat().zones().push_back(raiderZone());
        s.threat().rebuild();
        s.setOwnedSettlements({"sanctuary", "depot"});
    };

    // The rule.
    LogisticsSim sim(g, b, 301);
    withRaiders(sim);
    const auto risky = sim.planRoute("sanctuary", "depot", CarrierKind::Brahmin);
    CHECK(risky && risky->steps.size() == 4);  // over the bridge
    CHECK(sim.routeWinChance(*risky, b.carrier(CarrierKind::Brahmin).armor) < b.autoConvoyMinWin);
    CHECK(!sim.autoConvoyMayGo(*risky, 0.0));
    const int need = sim.autoConvoyEscort(*risky);  // sized to the road (its own test below)
    CHECK(need >= 1 && sim.autoConvoyMayGo(*risky, need));
    const auto quiet = sim.planRoute("n1", "n2", CarrierKind::Brahmin);
    CHECK(quiet && sim.routeWinChance(*quiet, 1.0) == 1.0 && sim.autoConvoyMayGo(*quiet, 0.0));

    // Shell runs: nobody in the reserve, it waits; not tried on every step.
    sim.setArtillery(true);
    sim.setArtilleryBatteries({"depot"});
    CHECK(sim.donateCastleShell(2));
    auto shellRun = [&]() -> const Caravan* {
        for (const auto& c : sim.caravans())
            if (c.ammoRun) return &c;
        return nullptr;
    };
    sim.advance(0.25);
    CHECK(shellRun() == nullptr);
    CHECK(sim.artilleryBatteries()[0].runRetryAt >= sim.now() + b.autoConvoyRetryHours - 0.5);
    sim.returnTroops(10.0);
    sim.advance(1.0);
    CHECK(shellRun() == nullptr);  // the men are back, the run waits its hours
    for (int i = 0; i < 40 && !shellRun(); ++i) sim.advance(0.25);
    const Caravan* run = shellRun();
    CHECK(run != nullptr);
    if (run) {
        CHECK_NEAR(run->escortTroops, need, 1e-9);  // what its road needs
        CHECK(run->escortPower > 0.0);
        CHECK_NEAR(sim.manpower(), 10.0 - need, 1e-9);
    }

    // Quartermaster runs: the same.
    LogisticsSim qm(g, b, 302);
    withRaiders(qm);
    qm.setQuartermaster(true);
    CHECK(qm.nextSupplyRuns().empty());
    CHECK_NEAR(qm.supplyRetryAt(), qm.now() + b.autoConvoyRetryHours, 1e-9);
    qm.returnTroops(10.0);
    CHECK(qm.nextSupplyRuns().empty());  // waits its hours
    qm.advance(b.autoConvoyRetryHours + 0.1);
    const auto runs = qm.nextSupplyRuns();
    CHECK(runs.size() == 1 && runs[0] == "depot");
    // Two runs due, men for one: the second, left with nobody, waits.
    RoadGraph g2 = makeGraph();
    g2.addNode({"farm", "Farm", NodeKind::Settlement, {60000, -2000}, 0.0, "", ""});
    g2.addEdge("farm", "c", RoadKind::Street);
    LogisticsSim two(g2, b, 305);
    two.threat().zones().push_back(raiderZone());
    two.threat().rebuild();
    two.setOwnedSettlements({"sanctuary", "depot", "farm"});
    two.setQuartermaster(true);
    const auto fromDepot = two.planRoute("depot", "sanctuary", CarrierKind::Brahmin);
    const auto fromFarm = two.planRoute("farm", "sanctuary", CarrierKind::Brahmin);
    CHECK(fromDepot && fromFarm);
    const int needDepot = fromDepot ? two.autoConvoyEscort(*fromDepot) : 0;
    const int needFarm = fromFarm ? two.autoConvoyEscort(*fromFarm) : 0;
    CHECK(needDepot >= 1 && needFarm >= 1);
    two.returnTroops(b.autoConvoyKeepMen + std::max(needDepot, needFarm));
    const auto one = two.nextSupplyRuns();
    CHECK(one.size() == 1);
    if (one.size() == 1)  // the game layer sends it with the men its road needs
        CHECK_NEAR(two.supplyRunEscortFor(one[0]), one[0] == "depot" ? needDepot : needFarm, 1e-9);

    // C.H.A.S.E.'s construction convoys: the same; the player's own go as he sends them.
    LogisticsSim cb(g, b, 303);
    withRaiders(cb);
    DispatchOrder o = order("sanctuary", "", someCargo(10, 0));
    o.escortPower = 0.0;
    const auto refused = cb.dispatchBuild(o, "c", true);
    CHECK(!refused && refused.error == DispatchError::NoEscort);
    CHECK(cb.caravans().empty());
    CHECK(cb.nextAutoCheckpoints().empty());  // C.H.A.S.E. waits before trying again
    CHECK(cb.dispatchBuild(o, "c", false));   // chosen by the player: it goes
    DispatchOrder mine = order("sanctuary", "depot", someCargo());
    mine.escortPower = 0.0;
    CHECK(cb.dispatch(mine));                 // a crate with no escort: it goes
    cb.returnTroops(10.0);
    CHECK(cb.dispatchBuild(o, "bridge", true));  // with men in the reserve it goes
}

// Convoys the simulation sends by itself take an escort sized to the worst road of their
// route (was: one man on any road): the fewest men with whom they win an ambush there with
// autoConvoyMinWin, at most autoConvoyMaxEscort, autoConvoyKeepMen left at home; too few
// men, or a road too deadly for the most it may take, and the convoy waits.
TEST(auto_convoy_escort_is_sized_to_the_worst_road) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    b.riskAversion = 0.0;  // the straight road, over the raiders' bridge
    b.artilleryNode = "sanctuary";
    b.arsenalHoursPerShell = 1e6;
    b.batterySelfHoursPerShell = 0.0;
    auto withRaiders = [&](LogisticsSim& s, double strength) {
        InfluenceZone z = raiderZone();
        z.strength = strength;
        s.threat().zones().push_back(z);
        s.threat().rebuild();
        s.setOwnedSettlements({"sanctuary", "depot"});
    };
    const double armor = b.carrier(CarrierKind::Brahmin).armor;
    auto defenseOf = [&](int men) {
        if (men <= 0) return armor;
        EscortSpec spec;
        spec.minutemen = men;
        return armor + escortPower(b, spec) * moraleFactor(escortMorale(b, spec));
    };

    // The fewest men that win on the worst road; quiet roads need nobody.
    LogisticsSim sim(g, b, 311);
    withRaiders(sim, 4.0);
    const auto risky = sim.planRoute("sanctuary", "depot", CarrierKind::Brahmin);
    CHECK(risky && risky->steps.size() == 4);
    if (!risky) return;
    const int need = sim.autoConvoyEscort(*risky);
    CHECK(need >= 2);  // more than the one man it used to take
    CHECK(sim.routeWinChance(*risky, defenseOf(need)) >= b.autoConvoyMinWin);
    CHECK(sim.routeWinChance(*risky, defenseOf(need - 1)) < b.autoConvoyMinWin);
    CHECK(!sim.autoConvoyMayGo(*risky, need - 1) && sim.autoConvoyMayGo(*risky, need));
    const auto quiet = sim.planRoute("n1", "n2", CarrierKind::Brahmin);
    CHECK(quiet && sim.autoConvoyEscort(*quiet) == 0);

    // A less dangerous road takes fewer men.
    LogisticsSim weaker(g, b, 312);
    withRaiders(weaker, 1.5);
    const auto milder = weaker.planRoute("sanctuary", "depot", CarrierKind::Brahmin);
    CHECK(milder && milder->steps.size() == 4);
    if (milder) {
        const int fewer = weaker.autoConvoyEscort(*milder);
        CHECK(fewer >= 0 && fewer < need);
    }

    // A road not even autoConvoyMaxEscort men would win: no run, however many men.
    Balance capped = b;
    capped.autoConvoyMaxEscort = need - 1;
    LogisticsSim cap(g, capped, 313);
    withRaiders(cap, 4.0);
    CHECK(cap.autoConvoyEscort(*risky) == -1 && !cap.autoConvoyMayGo(*risky, 100.0));
    cap.setArtillery(true);
    cap.setArtilleryBatteries({"depot"});
    CHECK(cap.donateCastleShell(2));
    cap.returnTroops(20.0);
    auto shellRun = [](const LogisticsSim& s) -> const Caravan* {
        for (const auto& c : s.caravans())
            if (c.ammoRun) return &c;
        return nullptr;
    };
    cap.advance(0.25);
    CHECK(shellRun(cap) == nullptr);
    CHECK(cap.artilleryBatteries()[0].runRetryAt >= cap.now() + b.autoConvoyRetryHours - 0.5);

    // The reserve keeps autoConvoyKeepMen at home: one man short, the run waits.
    sim.setArtillery(true);
    sim.setArtilleryBatteries({"depot"});
    CHECK(sim.donateCastleShell(2));
    sim.returnTroops(need + b.autoConvoyKeepMen - 1.0);
    CHECK_NEAR(sim.autoConvoySpareMen(), need - 1.0, 1e-9);
    sim.advance(0.25);
    CHECK(shellRun(sim) == nullptr);
    sim.returnTroops(1.0);
    for (int i = 0; i < 40 && !shellRun(sim); ++i) sim.advance(0.25);
    const Caravan* run = shellRun(sim);
    CHECK(run != nullptr);
    if (run) {
        CHECK_NEAR(run->escortTroops, need, 1e-9);
        CHECK_NEAR(sim.manpower(), b.autoConvoyKeepMen, 1e-9);
    }

    // An automatic construction convoy: the post's crew counts, the road may need more
    // men; those go back once the post is built, the crew stays.
    LogisticsSim cb(g, b, 314);
    withRaiders(cb, 4.0);
    const int crew = b.checkpointTiers[0].troops;
    const auto toC = cb.planRoute("sanctuary", "c", CarrierKind::Brahmin);
    CHECK(toC);
    if (!toC) return;
    const int needC = cb.autoConvoyEscort(*toC);
    CHECK(needC > crew);
    DispatchOrder o = order("sanctuary", "", someCargo(10, 0));
    o.escortPower = 0.0;
    cb.returnTroops(needC + b.autoConvoyKeepMen - 1.0);
    CHECK(!cb.dispatchBuild(o, "c", true, 0));  // one man short
    cb.returnTroops(1.0);
    const double before = cb.manpower();
    const auto sent = cb.dispatchBuild(o, "c", true, 0);
    CHECK(sent);
    CHECK(cb.caravans().size() == 1);
    if (cb.caravans().size() != 1) return;
    CHECK_NEAR(cb.caravans()[0].escortTroops, needC, 1e-9);
    CHECK(cb.caravans()[0].escortPower > 0.0);  // the extra men fight
    CHECK_NEAR(cb.manpower(), before - needC, 1e-9);
    cb.threat().zones().clear();  // nobody on the road now: it arrives
    cb.threat().rebuild();
    for (int i = 0; i < 400 && cb.threat().checkpoints().empty(); ++i) cb.advance(0.25);
    CHECK(cb.threat().checkpoints().size() == 1);
    if (!cb.threat().checkpoints().empty()) CHECK_NEAR(cb.threat().checkpoints()[0].troops, crew, 1e-9);
    CHECK_NEAR(cb.manpower(), before - crew, 1e-9);
}

// Walls and turrets take their share of the enemy's fire and are worn down by it (seen
// 2026-11-27: Hangman's Alley, shown at 55%, fell in its first hour with nobody left: every
// hit fell on its few settlers, none on its turrets). A defense shown above even odds
// holds; with nobody to man the walls the chance shown is nil and the place falls.
TEST(walls_take_their_share_of_the_fire) {
    Balance b;
    // A round: two militia behind 60 points of turrets against 18 raiders.
    Battle w;
    w.kind = BattleKind::SettlementDefense;
    w.faction = "raiders";
    w.minutemen = w.startMinutemen = 2.0;
    w.morale = 60.0;
    w.fixedDefense = 60.0;
    w.enemy = w.startEnemy = 18.0;
    CHECK(fightRound(w, b) == BattleOutcome::Ongoing);  // was: overrun in the first hour
    CHECK(w.fixedDefense < 60.0);                        // the walls took hits
    CHECK(w.minutemen > 1.5);                            // the people behind them few

    // In the war: walls and four settlers (two militia), shown above even odds: it holds.
    RoadGraph g = makeGraph();
    Balance q = noAmbushBalance();
    InfluenceZone rz = raiderZone();
    rz.center = {60000, 0};
    for (const double settlers : {4.0, 0.0}) {
        LogisticsSim sim(g, q, 304);
        sim.threat().zones().push_back(rz);
        sim.threat().rebuild();
        sim.setOwnedSettlements({"sanctuary", "depot"});
        CHECK(sim.setSettlementDefense("depot", 80.0, settlers));
        CHECK(sim.attackSettlement("depot"));
        double shown = -1.0;
        for (const auto& e : sim.drainEvents())
            if (e.type == EventType::SettlementAttacked) shown = e.winChance;
        sim.advance(q.zoneHoldHours + 16.0);
        bool held = false, fell = false;
        for (const auto& e : sim.drainEvents()) {
            held |= e.type == EventType::SettlementHeld;
            fell |= e.type == EventType::SettlementOccupied;
        }
        if (settlers > 0.0) {
            CHECK(shown > 0.55);
            CHECK(held && !fell);
            CHECK(!sim.isOccupied(g.find("depot")));
        } else {  // turrets alone: nobody to man them
            CHECK_NEAR(shown, 0.0, 1e-12);
            CHECK(fell && !held);
        }
    }
}

// A place the game never calls cleared whose people are all gone outdoors (killed, or taken
// away by a quest: Gunners Plaza) is cleared after two looks in a row, its sector emptied
// with it, and that is saved; its people seen there again: theirs again.
TEST(a_place_whose_people_are_gone_is_cleared) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    LogisticsSim sim(g, b, 186);
    InfluenceZone camp = raiderZone();
    camp.location = "Fallout4.esm|0x5";
    sim.threat().zones() = {camp};
    sim.threat().rebuild();
    Site den;
    den.id = "den";
    den.name = "Den";
    den.pos = {40000, 0};
    den.location = "Fallout4.esm|0x5";
    den.native = "raiders";
    den.people = {{40000, 500}};
    den.folkOut = 3;
    sim.sites() = {den};
    sim.markProvincesStale();
    sim.ensureProvinces();
    CHECK(!sim.notePeopleSeen(0, 0));  // one look is not enough (cells still loading)
    CHECK(!sim.threat().zones()[0].vacant);
    CHECK(!sim.notePeopleSeen(0, 1));  // one of them there: the count starts again
    CHECK(!sim.notePeopleSeen(0, 0));
    CHECK(sim.notePeopleSeen(0, 0));
    CHECK(sim.sites()[0].cleared());
    CHECK(sim.threat().zones()[0].vacant);
    {
        ByteWriter w;
        sim.save(w);
        RoadGraph g2 = makeGraph();
        LogisticsSim loaded(g2, b, 187);
        loaded.threat().zones() = {camp};
        loaded.sites() = {den};
        ByteReader r(w.data());
        CHECK(loaded.load(r) && r.atEnd());
        CHECK(loaded.sites()[0].peopleGone);
    }
    CHECK(sim.notePeopleSeen(0, 2));
    CHECK(!sim.sites()[0].cleared());
    CHECK(!sim.threat().zones()[0].vacant);
}

// A place's people seen back in a sector we hold (respawned after the game cleared it): our
// garrison there deals with them (a sweep), with nobody there it is an attack on the sector.
// Never just "theirs again" with our camp still standing round them (2026-12-04 Northern Star).
TEST(people_back_in_a_held_sector_mean_a_fight) {
    RoadGraph g = makeGraph();
    Balance b;
    for (auto& d : b.doctrines) d.attackPerDay = 0.0;
    for (const double garrison : {4.0, 0.0}) {
        LogisticsSim sim(g, b, 188);
        InfluenceZone camp = raiderZone();
        camp.location = "Fallout4.esm|0x5";
        sim.threat().zones() = {camp};
        sim.threat().rebuild();
        Site den;
        den.id = "den";
        den.name = "Den";
        den.pos = {40000, 0};
        den.location = "Fallout4.esm|0x5";
        den.native = "raiders";
        den.people = {{40000, 500}};
        den.folkOut = 3;
        den.clearedInGame = true;
        sim.sites() = {den};
        auto& z = sim.threat().zones()[0];
        z.playerHeld = true;
        z.garrison = garrison;
        sim.markProvincesStale();
        sim.ensureProvinces();
        CHECK(sim.notePeopleSeen(0, 5));
        if (garrison > 0.0) {
            CHECK(sim.threat().zones()[0].sweepPending);
            CHECK(!sim.threat().zones()[0].underAttack);
        } else {
            CHECK(sim.threat().zones()[0].underAttack);
        }
    }
}

// Restoring: only a place that is ours, its own people gone; never a settlement with a
// workbench, where the player and Sim Settlements build (2026-12-04: East Boston Prep was
// being restored round its raiders, Sanctuary's lamps were put up by our crew).
TEST(restoring_only_where_the_place_itself_is_ours) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b, 189);
    InfluenceZone ours = raiderZone();
    ours.playerHeld = true;
    sim.threat().zones() = {ours};
    sim.threat().rebuild();
    Site school;
    school.id = "school";
    school.name = "School";
    school.pos = {40000, 1000};
    school.native = "raiders";
    Site home;
    home.id = "home";
    home.name = "Home";
    home.pos = g.node(g.find("sanctuary")).pos;
    home.owner = "us";
    sim.sites() = {school, home};
    sim.setRestoreTotals("school", RestoreBoards, 2);
    sim.setRestoreTotals("home", RestoreLamp, 2);
    CHECK(!sim.restoreHeld("school"));  // its raiders are still there
    sim.sites()[0].peopleGone = true;
    CHECK(sim.restoreHeld("school"));
    CHECK(!sim.restoreHeld("home"));  // a settlement: never, whoever holds it
}

// Restoring only where our men are (2026-12-11): the own place of a sector we hold, or the
// place a manned post of ours stands at; another place inside the sector, or one beside a camp
// of another mod's Minutemen, is not ours to put back together.
TEST(restoring_only_at_the_place_our_men_hold) {
    RoadGraph g = makeGraph();
    Balance b = quietBalance();
    LogisticsSim sim(g, b, 190);
    InfluenceZone ours = raiderZone();  // its point (40000, 0), radius 15000
    ours.playerHeld = true;
    sim.threat().zones() = {ours};
    sim.threat().rebuild();
    Site hall;
    hall.id = "hall";
    hall.name = "Hall";
    hall.pos = {40500, 500};  // the sector's own place: the nearest to its point
    Site bank;
    bank.id = "bank";
    bank.name = "Bank";
    bank.pos = {43500, 0};  // inside the sector, but not its place
    Site house;
    house.id = "house";
    house.name = "House";
    house.pos = {20300, 200};  // by Junction A
    sim.sites() = {hall, bank, house};
    for (const char* id : {"hall", "bank", "house"}) sim.setRestoreTotals(id, RestoreLamp, 2);
    CHECK(sim.ownPlaceOfZone(0) == 0);
    CHECK(sim.restoreHeld("hall"));
    CHECK(!sim.restoreHeld("bank"));
    CHECK(!sim.restoreHeld("house"));
    // a post of ours manned at Junction A: the house it stands at is ours, the bank still not
    CHECK(sim.addCheckpoint("a", 1.0).has_value());
    CHECK(sim.placeOfNode(g.find("a")) == 2);
    CHECK(sim.restoreHeld("house"));
    CHECK(!sim.restoreHeld("bank"));
    // our colour on the map round it is not ours either (Commonwealth Bank, 2026-12-11)
    sim.sites()[1].owner = "us";
    CHECK(!sim.restoreHeld("bank"));
    // the sector lost: its place is not ours any more
    sim.threat().zones()[0].playerHeld = false;
    CHECK(!sim.restoreHeld("hall"));
}

// Posts by faction lore (2026-12-04): a post only where its faction can stand; the Gunners take
// a toll while things are calm (strong escorts pass unpaid) and rob our convoys when the war
// with us is hot; what they took is kept at the post and left lying there when it is taken.
TEST(posts_by_faction_lore) {
    RoadGraph g = makeGraph();
    Balance b = noAmbushBalance();
    b.enemyPostPerDay = 0.0;
    for (auto& d : b.doctrines)
        if (d.faction == "gunners") {
            d.postsCalm = 2.0;
            d.postsTight = 4.0;
            d.postScuttle = 0.0;
            d.postCalm = PostAct::Toll;
            d.postTight = PostAct::Rob;
            d.tollShare = 0.5;
            d.backDownAt = 1.5;
        }
    Balance noDetour = b;  // the long way round is too long: they come to the post
    noDetour.enemyPostDetour = 1.0;
    noDetour.riskAversion = 0.0;
    auto fresh = [&](unsigned seed, const Balance* with = nullptr) {
        auto sim = std::make_unique<LogisticsSim>(g, with ? *with : b, seed);
        InfluenceZone gz = gunnerZone("gz", {40000, 0});
        gz.radius = 30000;
        sim->threat().zones() = {gz};
        sim->threat().rebuild();
        sim->setOwnedSettlements({"sanctuary", "depot"});
        return sim;
    };
    // where it can stand
    {
        auto sim = fresh(400);
        Site den;
        den.id = "den";
        den.name = "Den";
        den.pos = g.node(g.find("c")).pos;
        den.native = "raiders";
        sim->sites() = {den};
        sim->markProvincesStale();
        CHECK(!sim->addEnemyPost("c", "gunners", 0));  // the raiders still live there
        sim->sites()[0].peopleGone = true;
        sim->markProvincesStale();
        CHECK(sim->addEnemyPost("c", "gunners", 0));
    }
    const NodeIndex bridge = g.find("bridge");
    // a toll, once, kept at the post
    {
        auto sim = fresh(401);
        CHECK(sim->addEnemyPost("bridge", "gunners", 0));
        CHECK(sim->postActNow(*sim->threat().enemyPostAt(bridge)) == PostAct::Toll);
        auto o = order("sanctuary", "depot", someCargo(500, 4));
        o.escortPower = 0.0;
        CHECK(sim->dispatch(o));
        bool tolled = false;
        for (int h = 0; h < 48; ++h) {
            sim->advance(1.0);
            for (const auto& e : sim->drainEvents())
                if (e.type == EventType::TollPaid) {
                    CHECK(!tolled);  // once
                    tolled = !e.flag && e.ours > 0.0 && e.node == bridge && e.faction == "gunners";
                }
        }
        CHECK(tolled);
        bool kept = false;
        for (const auto& l : sim->loot()) kept |= l.lair == bridge && !l.cargo.empty();
        CHECK(kept);
        CHECK(sim->postClearedByPlayer("bridge"));  // taken: what they took lies there
        for (const auto& l : sim->loot()) CHECK(l.lair != bridge);
    }
    // a strong escort passes unpaid
    {
        auto sim = fresh(402);
        CHECK(sim->addEnemyPost("bridge", "gunners", 0));
        auto o = order("sanctuary", "depot", someCargo(500, 4));
        o.escortPower = 1000.0;
        CHECK(sim->dispatch(o));
        bool through = false;
        for (int h = 0; h < 48; ++h) {
            sim->advance(1.0);
            for (const auto& e : sim->drainEvents()) through |= e.type == EventType::TollPaid && e.flag;
        }
        CHECK(through);
        CHECK(sim->loot().empty());
    }
    // a search (the Brotherhood's way): only the weapons are taken
    {
        Balance searching = b;
        for (auto& d : searching.doctrines)
            if (d.faction == "gunners") d.postCalm = PostAct::Search;
        auto sim = fresh(405, &searching);
        CHECK(sim->addEnemyPost("bridge", "gunners", 0));
        auto o = order("sanctuary", "depot", someCargo(500, 4));
        o.escortPower = 0.0;
        CHECK(sim->dispatch(o));
        for (int h = 0; h < 48; ++h) sim->advance(1.0);
        bool onlyWeapons = false;
        for (const auto& l : sim->loot())
            if (l.lair == bridge) {
                onlyWeapons = !l.cargo.empty();
                for (const auto& s : l.cargo.stacks()) onlyWeapons = onlyWeapons && s.category == CargoCategory::Weapons;
            }
        CHECK(onlyWeapons);
    }
    // a friendly faction's post does nothing to us, and friendly factions build none
    {
        Balance friendly = b;
        for (auto& d : friendly.doctrines)
            if (d.faction == "brotherhood") {
                d.postCalm = PostAct::Search;
                d.postsCalm = 2.0;
            }
        LogisticsSim sim(g, friendly, 406);
        Checkpoint p;
        p.node = bridge;
        p.faction = "brotherhood";
        p.troops = 3.0;
        CHECK(sim.postActNow(p) == PostAct::None);
    }
    // the war is hot: they stop it at the post
    {
        auto sim = fresh(403, &noDetour);
        CHECK(sim->addEnemyPost("bridge", "gunners", 0));
        CHECK(sim->addEnemyPost("n2", "gunners", 0));
        CHECK(sim->postClearedByPlayer("n2"));  // we hurt them: the war is tight for them
        CHECK(sim->warTight("gunners"));
        CHECK(sim->postActNow(*sim->threat().enemyPostAt(bridge)) == PostAct::Rob);
        auto o = order("sanctuary", "depot", someCargo(500, 4));
        o.escortPower = 0.0;
        const auto id = sim->dispatch(o);
        CHECK(id);
        bool stopped = false;
        for (int h = 0; h < 48 && !stopped; ++h) {
            sim->advance(1.0);
            for (const auto& e : sim->drainEvents()) stopped |= e.type == EventType::AmbushStarted && e.faction == "gunners";
        }
        CHECK(stopped);
        bool atPost = false;
        for (const auto& c : sim->caravans()) atPost |= c.id == id.id && c.stoppedAt == bridge;
        CHECK(atPost);
        // saved (v39): the post that stopped it and the posts it came past
        ByteWriter w;
        sim->save(w);
        auto back = fresh(404, &noDetour);
        ByteReader r(w.data());
        CHECK(back->load(r) && r.atEnd());
        bool kept = false;
        for (const auto& c : back->caravans()) kept |= c.id == id.id && c.stoppedAt == bridge && c.postsPassed.size() == 1;
        CHECK(kept);
    }
}

// A settlement under attack takes reinforcements from the reserve; those left when it holds
// stay as its garrison.
TEST(reinforce_a_settlement_defense) {
    RoadGraph g = makeGraph();
    Balance q = noAmbushBalance();
    InfluenceZone rz = raiderZone();
    rz.center = {60000, 0};
    LogisticsSim sim(g, q, 305);
    sim.threat().zones().push_back(rz);
    sim.threat().rebuild();
    sim.setOwnedSettlements({"sanctuary", "depot"});
    CHECK(sim.setSettlementDefense("depot", 20.0, 4.0));
    CHECK(sim.attackSettlement("depot"));
    sim.returnTroops(30.0);
    std::uint32_t id = 0;
    for (double t = 0.0; t < q.zoneHoldHours + 2.0 && id == 0; t += 0.25) {
        sim.advance(0.25);
        for (const auto& bt : sim.battles())
            if (bt.kind == BattleKind::SettlementDefense && bt.outcome == BattleOutcome::Ongoing) id = bt.id;
    }
    CHECK(id != 0);
    const double pool = sim.manpower();
    const double before = sim.battle(id)->minutemen;
    CHECK_NEAR(sim.reinforceBattle(id, 5.0), 5.0, 1e-9);
    CHECK_NEAR(sim.battle(id)->minutemen, before + 5.0, 1e-9);
    CHECK_NEAR(sim.manpower(), pool - 5.0, 1e-9);
}

// Who gives up is one rule in 3D and in the sim: the Gunners only when encircled and our
// mercy is known (>= 0.7); super mutants and creatures never; raiders do. A taken sector
// yields captives only from those who give up.
TEST(gunners_give_up_only_encircled_with_mercy) {
    RoadGraph g;
    g.addNode({"hq", "Gunner HQ", NodeKind::Lair, {0, 0}, 0.0, "", "gunners", "", "front"});
    Balance b = quietBalance();
    const_cast<Doctrine&>(b.doctrine("gunners")).captives = 3.0;
    LogisticsSim sim(g, b);
    CHECK(sim.mercy() < 0.7);
    CHECK(!sim.takesCaptivesFrom("gunners", BattlePlan::Encircle));
    sim.setMercy(0.8);
    CHECK(sim.takesCaptivesFrom("gunners", BattlePlan::Encircle));
    CHECK(!sim.takesCaptivesFrom("gunners", BattlePlan::Flank));
    CHECK(!sim.takesCaptivesFrom("gunners", std::nullopt));  // cleared by the player in 3D: its own captives
    CHECK(sim.takesCaptivesFrom("raiders", BattlePlan::Frontal));
    CHECK(!sim.takesCaptivesFrom("supermutants", BattlePlan::Encircle));
    CHECK(!sim.takesCaptivesFrom("ghouls", BattlePlan::Encircle));

    // the sector's salvage: no captives from a Gunner lair taken by a flank attack...
    LogisticsSim flank(g, b);
    flank.setMercy(0.8);
    flank.threat().zones().push_back(gunnerZone("front", {0, 0}));
    CHECK(flank.lairCleared("hq", false, BattlePlan::Flank));
    CHECK(flank.lastSalvage().recruits == 0.0);
    CHECK(flank.lastSalvage().zone == 0);
    // ...some from one encircled with our mercy known, none when it is not
    LogisticsSim ring(g, b);
    ring.setMercy(0.8);
    ring.threat().zones().push_back(gunnerZone("front", {0, 0}));
    CHECK(ring.lairCleared("hq", true, BattlePlan::Encircle));
    CHECK(ring.lastSalvage().recruits >= 1.0);
    LogisticsSim harsh(g, b);
    harsh.setMercy(0.3);
    harsh.threat().zones().push_back(gunnerZone("front", {0, 0}));
    CHECK(harsh.lairCleared("hq", true, BattlePlan::Encircle));
    CHECK(harsh.lastSalvage().recruits == 0.0);
}

TEST(walk_routes_positions_approaches_and_blocked_crossings) {
    RoadGraph g;
    g.addNode({"home", "Home", NodeKind::Settlement, {0, 0}});
    g.addNode({"other_lair", "Other lair", NodeKind::Lair, {2000, 0}});
    g.addNode({"bridge", "Bridge", NodeKind::Bridge, {1000, 300}});
    const auto crossing = g.addEdge("home", "other_lair", RoadKind::Street);
    const auto first = g.addEdge("home", "bridge", RoadKind::Street, 2000);
    g.addEdge("bridge", "other_lair", RoadKind::Street);
    ConfigReport report;
    CHECK(loadWalkRoutes(R"({
      "approaches": [{"id":"approach_weston", "zone":"weston", "name":"Weston", "pos":[800,1300,30], "via":"bridge"}],
      "paths": [
        {"a":"home", "b":"other_lair", "points":[], "reason":"Bridge deck missing"},
        {"a":"home", "b":"bridge", "points":[[0,0,10],[500,400,90],[1000,0,30]]},
        {"a":"bridge", "b":"approach_weston", "points":[[1000,0,30],[800,1300,30]]}
      ]})", g, report));
    CHECK(g.edge(crossing).blocked);
    CHECK_NEAR(g.edge(first).length, 2000, 1e-9);
    CHECK_NEAR(g.roadPoint(first, g.find("home"), 0.5).pos.y, 400, 1e-9);
    CHECK_NEAR(g.roadPoint(first, g.find("bridge"), 0.5).z, 90, 1e-9);
    CHECK(g.remainingPath(first, g.find("home"), 0.5).size() == 2);

    Balance balance = noAmbushBalance();
    LogisticsSim sim(g, balance, 30);
    const auto route = sim.planRoute("home", "other_lair", CarrierKind::Brahmin);
    CHECK(route && route->steps.size() == 2 && route->detourReason.find("Bridge deck missing") != std::string::npos);
    InfluenceZone weston = raiderZone();
    weston.id = "weston";
    weston.center = {800, 1300};
    sim.threat().zones().push_back(weston);
    weston.id = "unmapped";
    sim.threat().zones().push_back(weston);
    CHECK(sim.orderTargetNode(LogisticsSim::OrderKind::Assault, "weston") == g.find("approach_weston"));
    CHECK(sim.orderTargetNode(LogisticsSim::OrderKind::Assault, "unmapped") == kInvalidNode);

    RoadGraph oldGraph = makeGraph();
    const auto oldEdge = oldGraph.edgesAt(oldGraph.find("sanctuary")).front();
    const auto& edge = oldGraph.edge(oldEdge);
    CHECK(distance(oldGraph.pointOnEdge(oldEdge, edge.a, 0.5),
                   lerp(oldGraph.node(edge.a).pos, oldGraph.node(edge.b).pos, 0.5)) < 1e-9);
}

TEST(ground_planner_prefers_an_open_verified_road_to_a_short_rubble_trace) {
    RoadGraph graph;
    graph.addNode({"west", "West", NodeKind::Settlement, {0, 0}});
    graph.addNode({"east", "East", NodeKind::Settlement, {2000, 0}});
    graph.addNode({"dry", "Dry turn", NodeKind::Junction, {1000, 500}});
    graph.addEdge("west", "east", RoadKind::Rubble);
    graph.addEdge("west", "dry", RoadKind::Street);
    graph.addEdge("dry", "east", RoadKind::Street);
    graph.setPath({"west", "east", {{0, 0}, {2000, 0}}, {}, "Walkable connection unverified", false});
    graph.setPath({"west", "dry", {{0, 0}, {1000, 500}}, {}, "", true});
    graph.setPath({"dry", "east", {{1000, 500}, {2000, 0}}, {}, "", true});
    LogisticsSim sim(graph, noAmbushBalance());
    const auto route = sim.planRoute("west", "east", CarrierKind::Brahmin);
    CHECK(route && route->steps.size() == 2 && route->steps.front().to == graph.find("dry"));
    const auto reverse = sim.planRoute("east", "west", CarrierKind::Brahmin);
    CHECK(reverse && reverse->steps.size() == 2 && reverse->steps.front().to == graph.find("dry"));
}

TEST(place_knowledge_gates_orders_and_survives_recon_expiry) {
    auto graph = makeGraph();
    Balance balance = quietBalance();
    balance.intelDays = 0.1;
    LogisticsSim sim(graph, balance);
    auto zone = raiderZone();
    zone.location = "Fallout4.esm|0x12345";
    sim.threat().zones().push_back(zone);
    Site site;
    site.id = "old_camp";
    site.name = "Old camp";
    site.pos = {41000, -1000};
    site.location = zone.location;
    sim.sites().push_back(site);
    sim.threat().rebuild();
    sim.returnTroops(40.0);
    using K = LogisticsSim::OrderKind;
    const auto place = [&] { return sim.placeKnowledge(PlaceKind::Sector, 0); };
    CHECK(place().level == KnowledgeLevel::Unknown);
    CHECK(sim.zoneName(0) == "an unknown place");
    CHECK(sim.siteDisplayName(0) == "an unknown place");
    CHECK(sim.orderTargets(K::Assault, {}).empty());
    CHECK(!sim.sendOrder(K::Assault, zone.id, 20.0, 0.0, BattlePlan::Frontal));

    sim.learnSite(site.id, KnowledgeLevel::Heard, "Heard from a trader");
    CHECK(place().level == KnowledgeLevel::Heard && place().reportedHolder.empty());
    CHECK(distance(sim.reportedPosition(zone.center, place().level), zone.center) > 0.0);
    sim.learnSite(site.id, KnowledgeLevel::Heard, "Heard from a guard", "raiders");
    CHECK(place().reportedHolder == "raiders");
    CHECK(sim.orderTargets(K::Assault, {}).empty());
    CHECK(!sim.startMarch(K::Assault, zone.id, 20.0, 0.0, BattlePlan::Frontal));
    CHECK(sim.manpower() > 0.0 && sim.battles().empty());

    sim.scoutSector(0, "Scouted by our agent");
    CHECK(place().level == KnowledgeLevel::Scouted && sim.intelOn(0));
    CHECK(place().source == "Heard from a trader");
    CHECK(sim.orderTargets(K::Assault, {}) == std::vector<std::string>{zone.id});
    ByteWriter writer;
    sim.save(writer);

    LogisticsSim loaded(graph, balance);
    loaded.threat().zones().push_back(zone);
    loaded.sites().push_back(site);
    ByteReader reader(writer.data());
    CHECK(loaded.load(reader) && reader.atEnd());
    CHECK(loaded.intelOn(0));
    loaded.advance(3.0);
    CHECK(!loaded.intelOn(0));
    const auto known = loaded.placeKnowledge(PlaceKind::Sector, 0);
    CHECK(known.level == KnowledgeLevel::Found && known.source == place().source);
    CHECK_NEAR(known.learnedAt, place().learnedAt, 1e-9);
    CHECK(loaded.orderTargets(K::Assault, {}) == std::vector<std::string>{zone.id});
}

TEST(v44_held_and_contested_sectors_migrate_without_revealing_appended_zones) {
    auto graph = makeGraph();
    auto balance = quietBalance();
    LogisticsSim before(graph, balance);
    before.threat().zones().push_back(raiderZone());
    before.threat().zones().push_back(gunnerZone("fought_over", {60000, 0}));
    before.threat().zones()[0].playerHeld = true;
    before.threat().zones()[1].suppression = 0.5;
    before.threat().zones()[1].suppressedUntil = 100.0;
    ByteWriter writer;
    before.save(writer);
    auto old = writer.data();
    // The v45 suffix has the briefing flag and two zero record counts here, v46 two more.
    old.resize(old.size() - 12 - 17);
    old[4] = 44;

    LogisticsSim after(graph, balance);
    after.threat().zones().push_back(raiderZone());
    after.threat().zones().push_back(gunnerZone("fought_over", {60000, 0}));
    after.threat().zones().push_back(gunnerZone("new_sector", {100000, 0}));
    ByteReader reader(old);
    CHECK(after.load(reader) && reader.atEnd());
    CHECK(after.placeKnowledge(PlaceKind::Sector, 0).level == KnowledgeLevel::Found);
    CHECK(after.placeKnowledge(PlaceKind::Sector, 1).level == KnowledgeLevel::Found);
    CHECK(after.placeKnowledge(PlaceKind::Sector, 2).level == KnowledgeLevel::Unknown);
    CHECK(after.threat().zones()[0].playerHeld);
    CHECK(!after.threat().zones()[2].playerHeld && !after.threat().zones()[2].vacant);
}

TEST(player_road_danger_ignores_hidden_sites_sectors_and_posts) {
    auto graph = makeGraph();
    auto balance = quietBalance();
    LogisticsSim sim(graph, balance);
    sim.threat().zones().push_back(raiderZone());
    const Vec2 pos{40000, 0};
    sim.threat().hazards().push_back({pos, 3.0, 2000.0, "gunners", 0});
    sim.addEnemyPost("bridge", "gunners", 0);
    const std::vector<std::uint8_t> hidden(1, 0);
    const std::vector<std::uint8_t> hiddenNodes(graph.nodeCount(), 0);
    const std::vector<std::uint8_t> visible(1, 1);
    CHECK(sim.threat().samplePoint(pos).value > 0.0);
    CHECK_NEAR(sim.threat().samplePoint(pos, hidden, hidden, hiddenNodes).value, 0.0, 1e-9);
    CHECK(sim.threat().samplePoint(pos, visible, hidden, hiddenNodes).value > 0.0);
    CHECK(sim.attackOrigin(0, {60000, 20000}) == "from the south-west");
}

TEST(libertalia_keeps_site_state_from_a_save_with_the_old_id) {
    auto graph = makeGraph();
    auto balance = quietBalance();
    LogisticsSim before(graph, balance);
    Site site;
    site.id = "liberitalia";
    site.owner = "us";
    site.stage = 2.0;
    site.peopleBack = true;
    site.peopleGone = true;
    before.sites().push_back(site);
    ByteWriter writer;
    before.save(writer);
    auto old = writer.data();
    old.resize(old.size() - 12 - 17);
    old[4] = 44;

    LogisticsSim after(graph, balance);
    site = {};
    site.id = "libertalia";
    after.sites().push_back(site);
    ByteReader reader(old);
    CHECK(after.load(reader) && reader.atEnd());
    CHECK(after.sites()[0].owner == "us");
    CHECK(after.sites()[0].peopleBack && after.sites()[0].peopleGone);
    CHECK_NEAR(after.sites()[0].stage, 2.0, 1e-9);
    CHECK(after.isSiteKnown("libertalia"));
    CHECK(after.isSiteKnown("liberitalia"));
}

TEST(a_settlement_tells_its_neighbours_once_not_on_every_load) {
    auto graph = makeGraph();
    auto balance = quietBalance();
    const auto addSites = [&](LogisticsSim& sim) {
        for (int i = 0; i < 8; ++i) {
            Site site;
            site.id = "near_" + std::to_string(i);
            site.name = site.id;
            site.pos = {graph.node(graph.find("sanctuary")).pos.x + 1000.0 * (i + 1), 300.0};
            sim.sites().push_back(site);
        }
    };
    const auto heardOf = [](const LogisticsSim& sim) {
        int n = 0;
        for (std::size_t i = 0; i < sim.sites().size(); ++i) n += sim.isSiteKnown(i) ? 1 : 0;
        return n;
    };
    LogisticsSim sim(graph, balance);
    addSites(sim);
    sim.setOwnedSettlements({"sanctuary"});
    const int first = heardOf(sim);
    CHECK(first == balance.knowledgeReportCount);
    sim.setOwnedSettlements({});
    sim.setOwnedSettlements({"sanctuary"});
    CHECK(heardOf(sim) == first);

    ByteWriter writer;
    sim.save(writer);
    LogisticsSim loaded(graph, balance);
    addSites(loaded);
    ByteReader reader(writer.data());
    CHECK(loaded.load(reader) && reader.atEnd());
    loaded.setOwnedSettlements({"sanctuary"});
    CHECK(heardOf(loaded) == first);

    // a v45 save did not keep who had told: those owned then are taken as having told
    auto old = writer.data();
    old.resize(old.size() - 12 - (4 + 4 + std::string("sanctuary").size() + 4));
    old[4] = 45;
    LogisticsSim before(graph, balance);
    addSites(before);
    ByteReader oldReader(old);
    CHECK(before.load(oldReader) && oldReader.atEnd());
    before.setOwnedSettlements({"sanctuary"});
    CHECK(heardOf(before) == first);
}

TEST(a_secret_place_is_known_only_by_being_there) {
    std::vector<Site> read;
    ConfigReport report;
    CHECK(loadSites(R"({"sites": [{"id": "a", "pos": [0, 0], "secret": true}, {"id": "b", "pos": [0, 0]}]})", read, report));
    CHECK(read.size() == 2 && read[0].secret && !read[1].secret);

    auto graph = makeGraph();
    auto balance = quietBalance();
    balance.knowledgeReportCount = 10;
    const Vec2 home = graph.node(graph.find("sanctuary")).pos;
    const auto addSites = [&](LogisticsSim& sim) {
        for (const bool secret : {true, false}) {
            Site site;
            site.id = secret ? "hidden_lab" : "open_lab";
            site.name = site.id;
            site.location = secret ? "Fallout4.esm|0x000681AC" : "Fallout4.esm|0x00000001";
            site.native = "raiders";
            site.secret = secret;
            site.pos = {home.x + 500.0, home.y + 500.0};
            sim.sites().push_back(site);
        }
    };
    const auto only = [](const LogisticsSim& sim) { return !sim.isSiteKnown("hidden_lab") && sim.isSiteKnown("open_lab"); };

    LogisticsSim told(graph, balance);  // by a settlement
    addSites(told);
    told.setOwnedSettlements({"sanctuary"});
    CHECK(only(told));
    LogisticsSim talk(graph, balance);  // in dialogue, notes, terminals
    addSites(talk);
    for (const char* id : {"hidden_lab", "open_lab"}) talk.learnSite(id, KnowledgeLevel::Heard, "Heard from a guard");
    CHECK(only(talk));
    LogisticsSim walked(graph, balance);  // on the ground over it
    addSites(walked);
    walked.discoverGround({home.x + 500.0, home.y + 500.0});
    CHECK(only(walked));
    LogisticsSim prisoners(graph, balance);
    addSites(prisoners);
    prisoners.addCaptives(home, 1.0, "raiders");
    CHECK(only(prisoners));
    LogisticsSim lookout(graph, balance);
    addSites(lookout);
    Foothold camp;
    camp.id = "camp";
    camp.pos = home;
    camp.active = true;
    lookout.footholds().push_back(camp);
    CHECK(only(lookout));

    walked.discoverLocation("Fallout4.esm|0x000681AC");
    CHECK(walked.isSiteKnown("hidden_lab"));
    told.revealSite("hidden_lab");
    CHECK(told.isSiteKnown("hidden_lab"));

    ByteWriter writer;
    walked.save(writer);
    LogisticsSim loaded(graph, balance);
    addSites(loaded);
    ByteReader reader(writer.data());
    CHECK(loaded.load(reader) && reader.atEnd());
    CHECK(loaded.isSiteKnown("hidden_lab"));

    // a v45 save may have it from hearsay: forgotten, the rest kept
    auto old = writer.data();
    old.resize(old.size() - 12 - 8);
    old[4] = 45;
    LogisticsSim before(graph, balance);
    addSites(before);
    ByteReader oldReader(old);
    CHECK(before.load(oldReader) && oldReader.atEnd());
    CHECK(only(before));
}
TEST(those_who_fight_to_the_death_tell_nothing) {
    auto graph = makeGraph();
    const auto balance = quietBalance();
    LogisticsSim sim(graph, balance);
    for (const char* side : {"supermutants", "raiders"}) {
        Site site;
        site.id = std::string(side) + "_camp";
        site.name = site.id;
        site.native = side;
        site.pos = {41000, -1000};
        sim.sites().push_back(site);
    }
    CHECK(!sim.canBeCaptive("supermutants") && sim.canBeCaptive("raiders"));
    sim.addCaptives({40000, 0}, 1.0, "supermutants");
    CHECK(!sim.isSiteKnown("supermutants_camp"));
    sim.addCaptives({40000, 0}, 1.0, "raiders");
    CHECK(sim.isSiteKnown("raiders_camp"));
}

TEST(guests_of_another_mod_make_a_place_friendly_and_no_target) {
    auto graph = makeGraph();
    const auto balance = quietBalance();
    LogisticsSim sim(graph, balance);
    auto zone = raiderZone();
    zone.location = "Fallout4.esm|0x000317EA";
    sim.threat().zones().push_back(zone);
    Site site;
    site.id = "office";
    site.name = "Office";
    site.pos = zone.center;
    site.location = zone.location;
    site.native = "raiders";
    site.clearedInGame = true;  // the player cleared it before they came
    sim.sites().push_back(site);
    sim.guestBases().push_back({"office", "cpd", "Other.esm", {0x10}, false});
    sim.updateZoneActivity();
    sim.learnSector(0, KnowledgeLevel::Found, "Scouted");
    using K = LogisticsSim::OrderKind;
    CHECK(sim.orderTargets(K::Assault, {}).size() == 1);

    sim.setGuestActive(0, true);
    CHECK(sim.guestBases()[0].active && sim.sites()[0].native == "cpd" && !sim.sites()[0].cleared());
    CHECK(sim.isFriendlyNative(sim.sites()[0].native));
    CHECK(sim.threat().zones()[0].activity == 0.0);
    CHECK(sim.orderTargets(K::Assault, {}).empty());
    sim.setGuestActive(0, false);
    CHECK(sim.sites()[0].native == "raiders" && sim.sites()[0].cleared());
    CHECK(sim.orderTargets(K::Assault, {}).size() == 1);

    // no man's land they moved into is not walked into either
    sim.threat().zones()[0].vacant = true;
    sim.setGuestActive(0, true);
    sim.returnTroops(20.0);
    CHECK(sim.orderTargets(K::Assault, {}).empty() && !sim.occupyVacant(0, 5.0));
    sim.setGuestActive(7, true);  // out of range: nothing

    // another save loaded while they live there: the place is its old people's until the game says
    LogisticsSim fresh(graph, balance);
    fresh.threat().zones().push_back(zone);
    ByteWriter writer;
    fresh.save(writer);
    ByteReader reader(writer.data());
    CHECK(sim.load(reader));
    CHECK(!sim.guestBases()[0].active && !sim.threat().zones()[0].guests && sim.sites()[0].native == "raiders");
    sim.setGuestActive(0, true);
    CHECK(sim.threat().zones()[0].guests && sim.sites()[0].native == "cpd");
}

TEST(land_held_in_another_war_is_ours_and_left_to_it) {
    auto graph = makeGraph();
    auto balance = quietBalance();
    for (auto& d : balance.doctrines) d.attackPerDay = 200.0;  // attacks at once where allowed
    LogisticsSim sim(graph, balance);
    auto zone = raiderZone();
    zone.location = "Fallout4.esm|0x000317EA";
    sim.threat().zones().push_back(zone);
    auto next = raiderZone();
    next.id = "next_raiders";
    next.center = {zone.center.x + 12000.0, zone.center.y};
    next.location = "Fallout4.esm|0x00000777";
    sim.threat().zones().push_back(next);
    sim.threat().rebuild();

    sim.setOtherWarLand({"Fallout4.esm|0x000317ea"});
    auto& z = sim.threat().zones()[0];
    CHECK(z.playerHeld && z.heldElsewhere && z.garrison == 0.0);
    CHECK(!sim.threat().zones()[1].playerHeld);
    CHECK(sim.leftToOtherWar(0) && !sim.leftToOtherWar(1));
    // people of the old owners seen there again start no fight and no sweep of ours
    CHECK(sim.peopleBackInHeldZone(0) == 0 && !z.sweepPending && !z.underAttack);
    Site near;
    near.id = "shed";
    near.pos = {zone.center.x + 100.0, zone.center.y};
    near.role = SiteRole::Base;
    sim.sites().push_back(near);
    CHECK(sim.siteLeftToOtherWar(sim.sites()[0]));
    const double men = sim.manpower();
    sim.advance(48.0);
    CHECK(z.playerHeld && !z.underAttack);
    CHECK(sim.sites()[0].owner.empty() && sim.sites()[0].stage == 0.0 && sim.manpower() >= men);
    for (const auto& e : sim.drainEvents()) CHECK(e.type != EventType::Encirclement || e.zone != 0);

    ByteWriter writer;
    sim.save(writer);
    LogisticsSim loaded(graph, balance);
    loaded.threat().zones() = {zone, next};
    ByteReader reader(writer.data());
    CHECK(loaded.load(reader) && reader.atEnd());
    CHECK(loaded.threat().zones()[0].playerHeld && loaded.threat().zones()[0].heldElsewhere);

    // lost there: lost here, its men come home
    loaded.setOtherWarLand({});
    CHECK(!loaded.threat().zones()[0].playerHeld && !loaded.threat().zones()[0].heldElsewhere);

    // a sector we took ourselves is attacked as before, but not while that war fights there
    LogisticsSim own(graph, balance);
    own.threat().zones() = {zone, next};
    own.threat().zones()[0].playerHeld = true;
    own.threat().rebuild();
    own.setOtherWarFights({"Fallout4.esm|0x000317EA"});
    own.advance(24.0);
    CHECK(own.threat().zones()[0].playerHeld && !own.threat().zones()[0].underAttack);
    own.setOtherWarFights({});
    bool attacked = false;
    for (int h = 0; h < 48 && !attacked; ++h) {
        own.advance(1.0);
        attacked = own.threat().zones()[0].underAttack || !own.threat().zones()[0].playerHeld;
    }
    CHECK(attacked);
    own.setOtherWarRaids(true);
    CHECK(own.settlementLeftToOtherWar(graph.find("sanctuary")));
    own.setOtherWarRaids(false);
    CHECK(!own.settlementLeftToOtherWar(graph.find("sanctuary")));
}

static Foothold waystation(std::string id, Vec2 pos = {40000, 0}) {
    Foothold camp;
    camp.id = std::move(id);
    camp.name = "Camp near an undiscovered place";
    camp.pos = pos;
    return camp;
}

TEST(waystations_wait_for_the_player_and_share_the_post_raid_limit) {
    auto graph = makeGraph();
    Balance balance;
    balance.checkpointRaidPerDay = 100000;
    LogisticsSim sim(graph, balance);
    sim.threat().zones() = {raiderZone()};
    sim.setOwnedSettlements({"sanctuary"});
    for (int i = 0; i < 30; ++i) {
        sim.footholds().push_back(waystation("camp_" + std::to_string(i)));
        sim.setCampActive(i, true);
    }
    sim.setPlayerSpot({40000, 0}, true);
    sim.advance(24);
    CHECK(sim.battleIds().empty());
    sim.campDefenses({}, true);
    sim.advance(1);
    CHECK(sim.battleIds().empty());
    sim.campDefenses({}, false);
    sim.advance(12);
    CHECK(sim.battleIds().size() == 1);
    CHECK(sim.attackAtHand());
    if (sim.battleIds().empty()) return;
    const auto id = sim.battleIds().front();
    CHECK(sim.battle(id)->round == 0);
    CHECK(sim.takeBattle3D(id));
    CHECK(sim.resolveBattle3D(id, 3, 0, 2));
    CHECK(sim.footholds()[0].lost());
    CHECK(sim.setCampActive(0, false));
    CHECK(sim.footholds()[0].occupier.empty());
}

TEST(lost_camp_has_enemy_ground_no_cover_and_two_ways_back) {
    auto graph = makeGraph();
    Balance balance;
    balance.checkpointRaidPerDay = 100000;
    LogisticsSim sim(graph, balance);
    sim.threat().zones() = {raiderZone()};
    sim.setOwnedSettlements({"sanctuary"});
    sim.footholds() = {waystation("camp_1")};
    sim.setCampActive(0, true);
    sim.advance(0.5);
    sim.campDefenses({{40100, 0}}, false);
    sim.advance(1);
    CHECK(sim.battleIds().empty());
    sim.campDefenses({}, false);
    sim.advance(0.25);
    CHECK(sim.battleIds().size() == 1);
    if (sim.battleIds().empty()) return;
    const auto id = sim.battleIds().front();
    sim.resolveBattle3D(id, 3, 0, 2);
    const auto& camp = sim.footholds()[0];
    CHECK(camp.lost() && camp.occupier == "raiders");
    CHECK(sim.campLabel(camp) == "Minutemen camp 1");
    CHECK(!sim.footholdNear(camp.pos, 20000));
    CHECK(sim.threat().coverSources().empty() && !sim.threat().hazards().empty());
    sim.ensureProvinces();
    CHECK(sim.provinces()[sim.provinceAt(camp.pos)] > 0);
    using K = LogisticsSim::OrderKind;
    CHECK(sim.orderTargets(K::Post, {}) == std::vector<std::string>{"camp_1"});
    ByteWriter saved;
    sim.save(saved);
    CHECK(sim.retakeCamp(camp.id) && camp.ours());
    CHECK(!sim.retakeCamp(camp.id));
    ByteReader reader(saved.data());
    CHECK(sim.load(reader) && reader.atEnd());
    CHECK(sim.footholds()[0].lost());
    sim.returnTroops(10);
    const auto assault = sim.sendOrder(K::Post, "camp_1", 5, 0, BattlePlan::Frontal);
    CHECK(assault.has_value());
    if (!assault) return;
    CHECK(!sim.retakeCamp("camp_1"));
    CHECK(sim.resolveBattle3D(*assault, 0, 10, 1));
    CHECK(sim.footholds()[0].ours() && sim.threat().coverSources().size() == 1);
    ByteReader again(saved.data());
    CHECK(sim.load(again));
    sim.setCampActive(0, false);
    CHECK(sim.orderTargets(K::Post, {}).empty() && sim.threat().hazards().empty());
    sim.setCampActive(0, true);
    CHECK(sim.footholds()[0].ours());
}

TEST(waystations_migrate_from_v46_and_lose_reach_when_isolated) {
    auto graph = makeGraph();
    Balance balance;
    LogisticsSim sim(graph, balance);
    ByteWriter writer;
    sim.save(writer);
    auto old = writer.data();
    old.resize(old.size() - 12);
    old[4] = 46;
    sim.footholds() = {waystation("camp_1")};
    ByteReader reader(old);
    CHECK(sim.load(reader) && reader.atEnd());
    sim.setCampActive(0, true);
    CHECK(sim.footholds()[0].ours() && sim.footholds()[0].cut);
    CHECK(sim.footholdNear({41000, 0}, 3000) && !sim.footholdNear({42000, 0}, 3000));
    sim.setOwnedSettlements({"sanctuary"});
    CHECK(!sim.footholds()[0].cut && sim.footholdNear({42000, 0}, 3000));
    sim.setCampActive(0, false);
    CHECK(!sim.footholdNear({40000, 0}, 3000));
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash still shows the test it was in
    int failedTests = 0;
    for (const auto& t : dplc_test::registry()) {
        const int before = dplc_test::failures();
        std::printf("[ RUN  ] %s\n", t.name);
        t.fn();
        if (dplc_test::failures() != before) {
            ++failedTests;
            std::printf("[ FAIL ] %s\n", t.name);
        } else {
            std::printf("[  OK  ] %s\n", t.name);
        }
    }
    std::printf("\n%zu tests, %d failed\n", dplc_test::registry().size(), failedTests);
    return failedTests == 0 ? 0 : 1;
}

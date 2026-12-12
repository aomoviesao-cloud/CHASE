#include "dplc/post_search.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

#include <nlohmann/json.hpp>

#include "dplc/config.hpp"

namespace dplc {

namespace {

using nlohmann::json;

constexpr double kPi = 3.14159265358979323846;

std::uint64_t mix(std::uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}

double h01(std::uint64_t seed, std::uint64_t a, std::uint64_t b = 0) {
    return static_cast<double>(mix(seed ^ mix(a * 0x100000001B3ull + b)) >> 11) / static_cast<double>(1ull << 53);
}

double wrap(double deg) {
    deg = std::fmod(deg, 360.0);
    return deg < 0.0 ? deg + 360.0 : deg;
}

double turnBetween(double a, double b) {
    const double d = std::fabs(wrap(a) - wrap(b));
    return d > 180.0 ? 360.0 - d : d;
}

// The turn between two axes (a line and its reverse are one axis), 0..90.
double axisTurn(double a, double b) {
    const double d = turnBetween(a, b);
    return d > 90.0 ? 180.0 - d : d;
}

Vec2 add(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
Vec2 sub(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
Vec2 mul(Vec2 a, double k) { return {a.x * k, a.y * k}; }
double dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }

// The heading whose forward (+y) points along d.
double headingOf(Vec2 d) { return wrap(std::atan2(d.x, d.y) * 180.0 / kPi); }

Footprint footAt(Vec2 pos, double heading, double z, const PieceShape& s) {
    Footprint f;
    const Vec2 r = headingRight(heading), u = headingForward(heading);
    f.center = {pos.x + r.x * s.offX + u.x * s.offY, pos.y + r.y * s.offX + u.y * s.offY};
    f.halfX = s.halfX;
    f.halfY = s.halfY;
    f.heading = heading;
    f.zMin = z + 8.0;
    f.zMax = z + std::max(16.0, s.height);
    return f;
}

// Something that stops a man walking through (a wall, a car, a building), at height z.
bool solidAt(const Footprint& o, double z) { return o.zMin < z + 60.0 && o.zMax > z + 50.0; }

// Tall enough to block the view.
bool blocksView(const Footprint& o, double z) {
    return o.zMax - o.zMin >= 150.0 && std::max(o.halfX, o.halfY) >= 60.0 && o.zMin < z + 120.0 && o.zMax > z + 160.0;
}

bool segHits(Vec2 a, Vec2 b, const Footprint& f) {
    const Vec2 r = headingRight(f.heading), u = headingForward(f.heading);
    const Vec2 da = sub(a, f.center), db = sub(b, f.center);
    const double p0[2] = {dot(da, r), dot(da, u)}, p1[2] = {dot(db, r), dot(db, u)};
    const double half[2] = {f.halfX, f.halfY};
    double t0 = 0.0, t1 = 1.0;
    for (int k = 0; k < 2; ++k) {
        const double d = p1[k] - p0[k];
        if (std::abs(d) < 1e-9) {
            if (std::abs(p0[k]) > half[k]) return false;
            continue;
        }
        double ta = (-half[k] - p0[k]) / d, tb = (half[k] - p0[k]) / d;
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta);
        t1 = std::min(t1, tb);
        if (t0 > t1) return false;
    }
    return true;
}

// How far p is from the asphalt (negative: on it), skipping roads far above or below z.
double roadGap(Vec2 p, double z, const std::vector<RoadSegment>& roads) {
    double best = 1e18;
    for (const auto& r : roads) {
        if (z < r.zMin - 400.0 || z > r.zMax + 400.0) continue;
        const double len = distance(r.a, r.b);
        double d = distance(r.a, p);
        if (len > 1.0) {
            const Vec2 ax = mul(sub(r.b, r.a), 1.0 / len);
            const double t = std::clamp(dot(sub(p, r.a), ax), 0.0, len);
            d = distance(add(r.a, mul(ax, t)), p);
        }
        best = std::min(best, d - r.halfWidth);
    }
    return best;
}

// Where the line a-b crosses a road's centre line (t along a-b, 0..1), the nearest to its middle.
std::optional<double> roadCrossing(Vec2 a, Vec2 b, double z, const std::vector<RoadSegment>& roads) {
    std::optional<double> best;
    for (const auto& r : roads) {
        if (z < r.zMin - 400.0 || z > r.zMax + 400.0) continue;
        const Vec2 d1 = sub(b, a), d2 = sub(r.b, r.a);
        const double den = d1.x * d2.y - d1.y * d2.x;
        if (std::abs(den) < 1e-9) continue;
        const Vec2 w = sub(r.a, a);
        const double t = (w.x * d2.y - w.y * d2.x) / den, s = (w.x * d1.y - w.y * d1.x) / den;
        if (t < 0.0 || t > 1.0 || s < -0.05 || s > 1.05) continue;
        if (!best || std::abs(t - 0.5) < std::abs(*best - 0.5)) best = t;
    }
    return best;
}

struct Line {
    Vec2 a, b;
    double za = 0.0, zb = 0.0;
};

struct Candidate {
    std::string mode;
    std::vector<Line> lines;
    const ChokeCut* cut = nullptr;
    double enemyHeading = 0.0;  // the side the line faces
};

struct Layout {
    double score = -1e18;
    std::vector<SearchTerm> terms;
    std::vector<LaidPiece> line;
    std::vector<LaidPiece> nests;
    double lineLength = 0.0, covered = 0.0;
    Vec2 gate;
    double gateZ = 0.0;
    bool gateOnRoad = false;
    int candidate = -1;
    std::uint64_t seed = 0;
    int boards = 0;
};

const CampItem* firstOfRole(const std::vector<CampItem>& kit, CampRole role) {
    for (const auto& k : kit)
        if (k.role == role && k.form) return &k;
    return nullptr;
}

std::vector<const CampItem*> allOfRole(const std::vector<CampItem>& kit, CampRole role) {
    std::vector<const CampItem*> out;
    for (const auto& k : kit)
        if (k.role == role && k.form) {
            bool dup = false;
            for (const auto* o : out) dup |= o->form == k.form;
            if (!dup) out.push_back(&k);
        }
    return out;
}

// Open line of sight from p toward the enemy: the share of nine rays (+-40 degrees, 1500
// long) that run clear, each counted by how far it gets.
double viewFrom(Vec2 p, double z, double enemyHeading, const std::vector<Footprint>& obstacles) {
    double sum = 0.0;
    for (int k = -4; k <= 4; ++k) {
        const Vec2 dir = headingForward(enemyHeading + k * 10.0);
        double reach = 1500.0;
        for (const auto& o : obstacles) {
            if (!blocksView(o, z)) continue;
            if (distance(o.center, p) > 1500.0 + o.halfX + o.halfY) continue;
            // the nearest hit along the ray, by halving
            const Vec2 end = add(p, mul(dir, reach));
            if (!segHits(p, end, o)) continue;
            double lo = 0.0, hi = reach;
            for (int it = 0; it < 10; ++it) {
                const double mid = (lo + hi) / 2.0;
                if (segHits(p, add(p, mul(dir, mid)), o)) hi = mid; else lo = mid;
            }
            reach = hi;
        }
        sum += reach / 1500.0;
    }
    return sum / 9.0;
}

}  // namespace

const NodeChokes* ChokeLibrary::find(std::string_view id) const {
    const auto it = nodes.find(std::string(id));
    return it == nodes.end() ? nullptr : &it->second;
}

BarrierStyle StyleLibrary::forForm(std::uint32_t form) const {
    if (const auto f = familyOf.find(form); f != familyOf.end())
        if (const auto s = families.find(f->second); s != families.end()) return s->second;
    return BarrierStyle{};
}

bool loadChokes(const std::string& text, ChokeLibrary& out, ConfigReport& report) {
    const json j = json::parse(text, nullptr, false, true);
    if (j.is_discarded() || !j.is_object() || !j.contains("nodes") || !j["nodes"].is_object()) {
        report.errors.push_back("chokes.json: not valid JSON or no 'nodes'");
        return false;
    }
    ChokeLibrary lib;
    for (const auto& [id, nj] : j["nodes"].items()) {
        NodeChokes nc;
        if (nj.contains("pos") && nj["pos"].is_array() && nj["pos"].size() >= 3) {
            nc.pos = {nj["pos"][0].get<double>(), nj["pos"][1].get<double>()};
            nc.z = nj["pos"][2].get<double>();
        }
        nc.triangles = nj.value("triangles", 0);
        if (nj.contains("cuts") && nj["cuts"].is_array())
            for (const auto& cj : nj["cuts"]) {
                ChokeCut c;
                c.axis = cj.value("axis", 0.0);
                c.r = cj.value("r", 0.0);
                c.width = cj.value("width", -1.0);
                if (cj.contains("road") && cj["road"].is_string()) c.road = cj["road"].get<std::string>();
                if (cj.contains("spans") && cj["spans"].is_array())
                    for (const auto& sj : cj["spans"]) {
                        if (!sj.is_array() || sj.size() < 7) continue;
                        ChokeSpan s;
                        s.a = {sj[0].get<double>(), sj[1].get<double>()};
                        s.za = sj[2].get<double>();
                        s.b = {sj[3].get<double>(), sj[4].get<double>()};
                        s.zb = sj[5].get<double>();
                        s.width = sj[6].get<double>();
                        c.spans.push_back(s);
                    }
                nc.cuts.push_back(std::move(c));
            }
        lib.nodes[id] = std::move(nc);
    }
    out = std::move(lib);
    return true;
}

bool loadStyle(const std::string& text, StyleLibrary& out, ConfigReport& report) {
    const json j = json::parse(text, nullptr, false, true);
    if (j.is_discarded() || !j.is_object() || !j.contains("families") || !j["families"].is_object()) {
        report.errors.push_back("style.json: not valid JSON or no 'families'");
        return false;
    }
    StyleLibrary lib;
    auto at = [](const json& a, std::size_t i, double fb) {
        return a.is_array() && a.size() > i && a[i].is_number() ? a[i].get<double>() : fb;
    };
    for (const auto& [fam, fj] : j["families"].items()) {
        BarrierStyle s;
        s.family = fam;
        const json none = json::array();
        const json& pitch = fj.contains("pitch") ? fj["pitch"] : none;
        s.pitchLo = at(pitch, 0, 0.9);
        s.pitch = at(pitch, 1, 1.0);
        s.pitchHi = at(pitch, 2, 1.1);
        const json& st = fj.contains("stagger") ? fj["stagger"] : none;
        s.stagger = at(st, 0, 0.15);
        s.staggerHi = at(st, 1, 0.6);
        const json& ji = fj.contains("jitter") ? fj["jitter"] : none;
        s.jitter = at(ji, 0, 6.0);
        s.jitterHi = at(ji, 1, 20.0);
        const json& run = fj.contains("run") ? fj["run"] : none;
        s.runMedian = static_cast<int>(at(run, 0, 2));
        s.runP90 = static_cast<int>(at(run, 1, 4));
        s.runMax = static_cast<int>(at(run, 2, 6));
        const json& gaps = fj.contains("gaps") ? fj["gaps"] : none;
        s.gapMedian = at(gaps, 1, 140.0);
        if (fj.contains("forms") && fj["forms"].is_array())
            for (const auto& f : fj["forms"])
                if (f.is_string()) {
                    try {
                        const auto form = static_cast<std::uint32_t>(std::stoul(f.get<std::string>(), nullptr, 16));
                        lib.familyOf[form] = fam;
                        lib.formsOf[fam].push_back(form);
                    } catch (...) {
                        report.warnings.push_back("style.json: bad form in " + fam);
                    }
                }
        lib.families[fam] = s;
    }
    if (j.contains("factions") && j["factions"].is_object())  // each faction's own look
        for (const auto& [fac, fj] : j["factions"].items()) {
            if (!fj.is_object()) continue;
            auto& shares = lib.factions[fac];
            for (const auto& [fam, v] : fj.items())
                if (v.is_number()) shares[fam] = v.get<double>();
        }
    out = std::move(lib);
    return true;
}

double StyleLibrary::share(const std::string& faction, const std::string& family) const {
    const auto f = factions.find(faction);
    if (f == factions.end()) return -1.0;
    const auto s = f->second.find(family);
    return s == f->second.end() ? 0.0 : s->second;
}

namespace {
std::int64_t bucketKey(Vec2 p) {
    const auto x = static_cast<std::int64_t>(std::floor(p.x / 1024.0)), y = static_cast<std::int64_t>(std::floor(p.y / 1024.0));
    return (x << 32) ^ (y & 0xffffffff);
}
Footprint placedShape(Vec2 origin, double z, double rot, const PieceShape& s) {
    Footprint f;
    const Vec2 r = headingRight(rot), u = headingForward(rot);
    f.center = {origin.x + r.x * s.offX + u.x * s.offY, origin.y + r.y * s.offX + u.y * s.offY};
    f.halfX = s.halfX;
    f.halfY = s.halfY;
    f.heading = rot;
    f.zMin = z + s.minZ;
    f.zMax = z + s.maxZ;
    return f;
}
}  // namespace

void SiteFeatures::index() {
    wallIdx_.clear();
    for (std::uint32_t i = 0; i < walls.size(); ++i) {
        const auto& f = walls[i].shape;
        const double r = std::hypot(f.halfX, f.halfY);
        for (double x = f.center.x - r; x <= f.center.x + r + 1024.0; x += 1024.0)
            for (double y = f.center.y - r; y <= f.center.y + r + 1024.0; y += 1024.0) {
                auto& v = wallIdx_[bucketKey({x, y})];
                if (v.empty() || v.back() != i) v.push_back(i);
            }
    }
}

std::vector<const SiteWall*> SiteFeatures::wallsNear(Vec2 p, double r) const {
    std::vector<const SiteWall*> out;
    std::vector<std::uint32_t> seen;
    for (double x = p.x - r; x <= p.x + r + 1024.0; x += 1024.0)
        for (double y = p.y - r; y <= p.y + r + 1024.0; y += 1024.0) {
            const auto it = wallIdx_.find(bucketKey({x, y}));
            if (it == wallIdx_.end()) continue;
            for (std::uint32_t i : it->second) {
                if (std::find(seen.begin(), seen.end(), i) != seen.end()) continue;
                seen.push_back(i);
                const auto& f = walls[i].shape;
                if (distance(f.center, p) <= r + std::hypot(f.halfX, f.halfY)) out.push_back(&walls[i]);
            }
        }
    return out;
}

std::vector<Footprint> SiteFeatures::wallShapesNear(Vec2 p, double r) const {
    std::vector<Footprint> out;
    for (const auto* w : wallsNear(p, r)) out.push_back(w->shape);
    return out;
}

std::vector<Footprint> SiteFeatures::streetsNear(Vec2 p, double r) const {
    std::vector<Footprint> out;
    for (const auto& f : streets)
        if (distance(f.center, p) <= r + std::hypot(f.halfX, f.halfY)) out.push_back(f);
    return out;
}

std::vector<Footprint> SiteFeatures::decksNear(Vec2 p, double r) const {
    std::vector<Footprint> out;
    for (const auto& f : decks)
        if (distance(f.center, p) <= r + std::hypot(f.halfX, f.halfY)) out.push_back(f);
    return out;
}

PieceShape SiteFeatures::shapeOf(std::uint32_t form) const {
    const auto it = shapes.find(form);
    return it == shapes.end() ? PieceShape{} : it->second;
}

bool loadFeatures(const std::string& text, SiteFeatures& out, ConfigReport& report) {
    const json j = json::parse(text, nullptr, false, true);
    if (j.is_discarded() || !j.is_object() || !j.contains("bases") || !j["bases"].is_array()) {
        report.errors.push_back("features.json: not valid JSON or no 'bases'");
        return false;
    }
    auto hex = [](const json& v) -> std::uint32_t {
        if (!v.is_string()) return 0;
        try {
            return static_cast<std::uint32_t>(std::stoul(v.get<std::string>(), nullptr, 16));
        } catch (...) {
            return 0;
        }
    };
    SiteFeatures f;
    std::vector<std::uint32_t> baseForm;
    for (const auto& b : j["bases"]) {
        if (!b.is_array() || b.size() < 8) {
            baseForm.push_back(0);
            continue;
        }
        const std::uint32_t form = hex(b[0]);
        baseForm.push_back(form);
        PieceShape s;
        s.halfX = b[1].get<double>();
        s.halfY = b[2].get<double>();
        s.offX = b[3].get<double>();
        s.offY = b[4].get<double>();
        s.height = b[5].get<double>();
        s.minZ = b[6].get<double>();
        s.maxZ = b[7].get<double>();
        f.shapes[form] = s;
    }
    auto baseAt = [&](const json& v) -> std::uint32_t {
        const auto i = v.is_number_integer() ? v.get<std::size_t>() : baseForm.size();
        return i < baseForm.size() ? baseForm[i] : 0;
    };
    if (j.contains("walls"))
        for (const auto& w : j["walls"]) {
            if (!w.is_array() || w.size() < 7) continue;
            SiteWall sw;
            sw.origin = {w[0].get<double>(), w[1].get<double>()};
            sw.z = w[2].get<double>();
            sw.rot = w[3].get<double>();
            sw.base = baseAt(w[4]);
            sw.material = static_cast<WallMaterial>(std::clamp(w[5].get<int>(), 0, 5));
            sw.ruined = w[6].get<int>() != 0;
            sw.shape = placedShape(sw.origin, sw.z, sw.rot, f.shapeOf(sw.base));
            f.walls.push_back(sw);
        }
    if (j.contains("streets"))
        for (const auto& s : j["streets"]) {
            if (!s.is_array() || s.size() < 5) continue;
            f.streets.push_back(placedShape({s[0].get<double>(), s[1].get<double>()}, s[2].get<double>(), s[3].get<double>(),
                                            f.shapeOf(baseAt(s[4]))));
        }
    if (j.contains("decks"))
        for (const auto& d : j["decks"]) {
            if (!d.is_array() || d.size() < 5) continue;
            Footprint fp;
            fp.center = {d[0].get<double>(), d[1].get<double>()};
            fp.zMin = fp.zMax = d[2].get<double>();
            fp.halfX = d[3].get<double>();
            fp.halfY = d[4].get<double>();
            f.decks.push_back(fp);
        }
    if (j.contains("templates") && j["templates"].is_object())
        for (const auto& [form, examples] : j["templates"].items()) {
            const std::uint32_t wall = hex(json(form));
            if (!wall || !examples.is_array()) continue;
            auto& list = f.templates[wall];
            for (const auto& ex : examples) {
                std::vector<RepairPiece> pieces;
                for (const auto& p : ex)
                    if (p.is_array() && p.size() >= 6) {
                        RepairPiece rp{baseAt(p[0]), p[1].get<double>(), p[2].get<double>(), p[3].get<double>(),
                                       p[4].get<double>(), p[5].get<double>()};
                        if (p.size() >= 8) {
                            rp.angleX = p[6].get<double>();
                            rp.angleY = p[7].get<double>();
                        }
                        pieces.push_back(rp);
                    }
                if (!pieces.empty()) list.push_back(std::move(pieces));
            }
        }
    for (const char* key : {"palette", "paletteBroken"})
        if (j.contains(key) && j[key].is_array())
            for (const auto& p : j[key])
                if (const auto form = hex(p)) (std::string(key) == "palette" ? f.palette : f.paletteBroken).push_back(form);
    f.index();
    out = std::move(f);
    return true;
}

void dropHulls(std::vector<Footprint>& obstacles, const std::vector<Footprint>& decks) {
    if (decks.empty()) return;
    std::erase_if(obstacles, [&](const Footprint& o) {
        int covered = 0;
        for (const auto& d : decks)
            if (contains(o, d.center) && o.zMin < d.zMax + 60.0 && ++covered >= 3) return true;
        return false;
    });
}

double layRuns(const GroundMap* ground, Vec2 a, Vec2 b, double za, double zb, double enemyHeading,
               const CampItem& item, const BarrierStyle& style, std::uint64_t seed,
               const std::vector<Footprint>& obstacles, int maxPieces, std::vector<LaidPiece>& out) {
    const double L = distance(a, b);
    if (L < 1.0 || maxPieces <= 0) return 0.0;
    const Vec2 d = mul(sub(b, a), 1.0 / L);
    Vec2 perp{-d.y, d.x};
    if (dot(perp, headingForward(enemyHeading)) < 0.0) perp = mul(perp, -1.0);  // toward the enemy
    const PieceShape& s = item.shape;
    const bool longX = s.halfX >= s.halfY;
    const double length = 2.0 * std::max(8.0, longX ? s.halfX : s.halfY);
    const double width = 2.0 * std::max(8.0, longX ? s.halfY : s.halfX);
    // the piece's front toward the enemy; its long side along the line
    const double baseHeading = longX ? headingOf(perp) : headingOf(d);
    const double tilt = roleTilt(item.role);
    int placed = 0;
    double covered = 0.0;
    int run = 0, inRun = 0;
    auto runSize = [&](int k) {
        const double u = h01(seed, 11, static_cast<std::uint64_t>(k));
        int n = style.runMedian + static_cast<int>(u * (std::max(style.runP90, style.runMedian) - style.runMedian + 1));
        if (u < 0.15) n = std::max(n, style.runMax);
        return std::clamp(n, 2, std::max(2, style.runMax));
    };
    int thisRun = runSize(0);
    double offset = 0.0;
    double t = 0.0;
    double step = length * std::clamp(style.pitch, 0.8, 1.0);
    t = step / 2.0 - 0.1 * length;
    std::uint64_t k = 0;
    while (t - step / 2.0 < L - 1.0) {
        if (placed >= maxPieces) break;
        ++k;
        const double pitch = std::clamp(style.pitch + (h01(seed, 21, k) - 0.5) * 0.1, 0.8, 1.0);
        step = length * pitch;
        const double wobble = (h01(seed, 31, k) - 0.5) * 0.2 * width;
        const double jitter = (h01(seed, 41, k) * 2.0 - 1.0) * std::min(style.jitter, 12.0) * 0.6;
        const Vec2 p = add(add(a, mul(d, std::min(t, L))), mul(perp, offset + wobble));
        const double zr = za + (zb - za) * std::clamp(t / L, 0.0, 1.0);
        const double heading = wrap(baseHeading + jitter + (h01(seed, 51, k) < 0.5 ? 0.0 : 180.0));
        const Footprint f = footAt(p, heading, zr, s);
        bool inWall = false;
        for (const auto& o : obstacles)
            // well inside a wall (not just touching its face, which would leave a gap beside it)
            if (solidAt(o, zr) && distance(o.center, f.center) < o.halfX + o.halfY + length &&
                (contains(o, f.center) || overlaps(f, o, -0.35 * length))) {
                inWall = true;
                break;
            }
        bool ok = inWall;  // a wall already closes this bit
        if (!inWall) {
            PlannedPiece at;
            at.pos = p;
            at.heading = heading;
            at.z = zr;
            at.placed = true;
            bool stands = true;
            if (ground) {
                const GroundFit fit = fitToGround(*ground, p, heading, zr + 40.0, s, tilt, 40.0);
                if (fit.ok) {
                    at.z = fit.z;
                    at.pitch = fit.pitch;
                    at.roll = fit.roll;
                } else if (fit.wet) {
                    // a bridge deck world.bin does not know: stand on the line's own height
                    // (the navmesh's) when it is clearly above the water
                    const auto w = ground->waterAt(p);
                    stands = w && zr > *w + 60.0;
                } else if (const auto gz = ground->at(p, zr + 40.0); gz && std::abs(*gz - zr) < 120.0) {
                    at.z = *gz;  // uneven: stand level on the navmesh's ground
                }
            }
            if (stands) {
                out.push_back({item.form, item.role, at, s});
                ++placed;
                ok = true;
            }
        }
        if (ok) covered += step;
        t += step;
        if (++inRun >= thisRun) {
            // a break: the next run steps aside and overlaps this one, so the line stays closed
            ++run;
            inRun = 0;
            thisRun = runSize(run);
            const double side = (run % 2 == 1) ? 1.0 : 0.0;
            const double sign = h01(seed, 61, static_cast<std::uint64_t>(run)) < 0.5 ? 1.0 : -1.0;
            const double stepAside = std::clamp(std::max(style.stagger, 0.6), 0.6, 0.95) * width;
            offset = side * sign * stepAside;
            t -= 0.25 * length;
        }
    }
    return std::min(covered, L);
}

PostPlan planPostSearch(const GroundMap& ground, const std::vector<Footprint>& allObstacles,
                        const std::vector<RoadSegment>& knownRoads, const SearchOrder& order,
                        const std::vector<Footprint>& yards, SearchReport* report) {
    const PostOrder& po = order.post;
    const RoadSpot& road = po.road;
    // the way the post holds: the road pieces near it, else (a dirt track, a street the
    // game built of other pieces, a pad) the road spot itself, 1500 each way
    std::vector<RoadSegment> roads = knownRoads;
    if (roadGap(road.pos, po.z, roads) > 0.0) {
        const Vec2 f = headingForward(road.heading);
        roads.push_back({add(road.pos, mul(f, -1500.0)), add(road.pos, mul(f, 1500.0)), std::max(150.0, road.halfWidth),
                         po.z - 200.0, po.z + 200.0});
    }
    const std::vector<CampItem>& kit = po.pieces;
    PostPlan out;
    out.pieces.resize(kit.size());
    out.pieceForms.resize(kit.size(), 0);
    for (std::size_t i = 0; i < kit.size(); ++i) out.pieceForms[i] = kit[i].form;

    std::vector<Footprint> obstacles;
    for (const auto& o : allObstacles)
        if (distance(o.center, road.pos) <= 2600.0 + o.halfX + o.halfY) obstacles.push_back(o);

    // toward the enemy along the road (as the classic planner)
    double dir = road.heading;
    if (po.enemyHeading && turnBetween(road.heading, *po.enemyHeading) > 90.0) dir = wrap(road.heading + 180.0);
    const double enemyAxis = po.enemyHeading ? *po.enemyHeading : dir;

    const StyleLibrary emptyStyle;
    const StyleLibrary& style = order.style ? *order.style : emptyStyle;
    // heaviest first: a stronger post builds its line of heavier things (sandbags and jersey
    // barriers at a small post, the military barricades at a strongpoint)
    auto heaviestFirst = [](std::vector<const CampItem*> v) {
        auto mass = [](const CampItem* c) { return c->shape.halfX * c->shape.halfY * std::max(1.0, c->shape.height); };
        std::stable_sort(v.begin(), v.end(), [&](const CampItem* a, const CampItem* b) { return mass(a) > mass(b); });
        return v;
    };
    const auto blocks = heaviestFirst(allOfRole(kit, CampRole::Block));
    const auto barriers = heaviestFirst(allOfRole(kit, CampRole::Barrier));
    const CampItem* blockItem = blocks.empty() ? (barriers.empty() ? nullptr : barriers.front()) : blocks.front();
    const CampItem* barrierItem = barriers.empty() ? blockItem : barriers.front();
    int watchCount = 0;
    for (const auto& k : kit) watchCount += k.role == CampRole::Watch ? 1 : 0;

    // A line between wooden walls is built of the game's own wooden barricades, between junk
    // walls of junk walls (style.json's families, most used first), by a faction that builds
    // with them: its own look measured round its people in the game (style.json "factions",
    // share >= kOwnLook; 2026-12-04, posts by faction lore: was "not by the Gunners"; measured,
    // the Gunners' are sandbag walls first, the raiders' shack and junk walls).
    constexpr double kOwnLook = 0.2;
    const SiteFeatures* site = order.features;
    std::vector<CampItem> woodItems, junkItems;
    const std::string look = po.faction.empty() ? std::string() : po.faction;
    auto builds = [&](const char* family) {
        if (look.empty()) return true;  // ours: as before
        const double s = style.share(look, family);
        return s < 0.0 ? look != "gunners" : s >= kOwnLook;
    };
    if (site) {
        auto fill = [&](const char* family, std::size_t n, std::vector<CampItem>& out) {
            const auto it = style.formsOf.find(family);
            if (it == style.formsOf.end()) return;
            for (std::size_t i = 0; i < it->second.size() && out.size() < n; ++i) {
                const std::uint32_t form = it->second[i];
                const PieceShape s = order.shapeOf ? order.shapeOf(form) : site->shapeOf(form);
                if (s.halfX > 1.0 && s.halfY > 1.0 && s.height >= 60.0)
                    out.push_back({CampRole::Barrier, form, roleTilt(CampRole::Barrier), s, 0.0});
            }
        };
        if (builds("barricade_wall")) fill("barricade_wall", 2, woodItems);
        if (builds("junk_wall")) fill("junk_wall", 3, junkItems);
    }
    // what the walls at a line's end are made of: 1 wood, 2 junk, 0 anything else
    auto materialAt = [&](Vec2 p) {
        if (!site) return 0;
        for (const auto* w : site->wallsNear(p, 160.0)) {
            const Vec2 r = headingRight(w->shape.heading), u = headingForward(w->shape.heading);
            const Vec2 d = sub(p, w->shape.center);
            const double ex = std::max(0.0, std::abs(dot(d, r)) - w->shape.halfX);
            const double ey = std::max(0.0, std::abs(dot(d, u)) - w->shape.halfY);
            if (std::hypot(ex, ey) > 160.0) continue;
            if (w->material == WallMaterial::Wood) return 1;
            if (w->material == WallMaterial::Junk) return 2;
        }
        return 0;
    };

    // 1. the candidate lines
    std::vector<Candidate> cands;
    if (order.chokes) {
        for (const auto& c : order.chokes->cuts) {
            if (c.width <= 0.0 || c.spans.empty()) continue;
            Candidate cand;
            cand.cut = &c;
            if (!c.road.empty()) {
                // a road's own cut: the enemy comes in along that road (one way); with no
                // front known, any road the post's road runs along
                const bool ahead = turnBetween(c.axis, enemyAxis) <= 60.0;
                if (!ahead && !(!po.enemyHeading && turnBetween(c.axis, enemyAxis + 180.0) <= 60.0)) continue;
                cand.mode = "road cut";
                cand.enemyHeading = c.axis;
            } else {
                if (axisTurn(c.axis, enemyAxis) > 35.0) continue;
                cand.mode = "cut";
                cand.enemyHeading = turnBetween(c.axis, enemyAxis) <= 90.0 ? c.axis : wrap(c.axis + 180.0);
            }
            for (const auto& s : c.spans)
                if (s.width >= 30.0 && distance(s.a, s.b) >= 30.0) cand.lines.push_back({s.a, s.b, s.za, s.zb});
            if (!cand.lines.empty()) cands.push_back(std::move(cand));
        }
        // a post holds the road: when some cut crosses it, the cuts that do not are gaps the
        // enemy does not come by on this road (a lane off to the side) and are left out
        auto crossesRoad = [&](const Candidate& c) {
            for (const auto& l : c.lines)
                if (roadCrossing(l.a, l.b, (l.za + l.zb) / 2.0, roads)) return true;
            return false;
        };
        const bool anyCrossing = std::any_of(cands.begin(), cands.end(), crossesRoad);
        if (anyCrossing) std::erase_if(cands, [&](const Candidate& c) { return !crossesRoad(c); });
    }
    {
        // a line across the road at each slide, out to the first wall each side
        const Vec2 rr = headingRight(road.heading);
        for (double slide : road.slides.empty() ? std::vector<double>{0.0} : road.slides) {
            const Vec2 c = add(road.pos, mul(headingForward(road.heading), slide));
            Vec2 ends[2];
            for (int sgn = 0; sgn < 2; ++sgn) {
                const double sd = sgn == 0 ? 1.0 : -1.0;
                double reach = road.halfWidth + 40.0;
                for (; reach < 1300.0; reach += 24.0) {
                    const Vec2 p = add(c, mul(rr, sd * reach));
                    bool hit = false;
                    for (const auto& o : obstacles)
                        if (solidAt(o, po.z) && contains(o, p)) {
                            hit = true;
                            break;
                        }
                    // the water closes it too (a bridge: the line spans the deck only)
                    if (const auto w = ground.waterAt(p); !hit && w)
                        if (const auto g = ground.at(p, po.z + 40.0);
                            g && *g < *w - 10.0 && !ground.onSurface(p, po.z, 60.0).value_or(false))
                            hit = true;
                    if (hit) break;
                }
                ends[sgn] = add(c, mul(rr, sd * reach));
            }
            Candidate cand;
            cand.mode = "road line";
            cand.enemyHeading = dir;
            cand.lines.push_back({ends[1], ends[0], po.z, po.z});
            cands.push_back(std::move(cand));
        }
    }
    for (double radius : {520.0, 720.0}) {
        // a ring round the post in the open
        const Vec2 c = add(road.pos, mul(headingForward(dir), -radius * 0.3));
        Candidate cand;
        cand.mode = "ring";
        cand.enemyHeading = dir;
        const int sides = 12;
        for (int i = 0; i < sides; ++i) {
            const Vec2 p0 = add(c, mul(headingForward(dir + i * 360.0 / sides), radius));
            const Vec2 p1 = add(c, mul(headingForward(dir + (i + 1) * 360.0 / sides), radius));
            cand.lines.push_back({p0, p1, po.z, po.z});
        }
        cands.push_back(std::move(cand));
    }

    // 2. lay each candidate (a few variations) and score it
    const double gateGap = po.safeRear ? std::max(po.gate, 360.0) : po.gate;
    std::vector<Layout> layouts;
    for (std::size_t ci = 0; ci < cands.size(); ++ci) {
        const Candidate& cand = cands[ci];
        for (int v = 0; v < std::max(1, order.variations); ++v) {
            Layout lay;
            lay.candidate = static_cast<int>(ci);
            lay.seed = mix(po.seed ^ mix(ci * 131 + static_cast<std::uint64_t>(v)));
            const double eh = cand.enemyHeading;
            // the gate: where a line crosses the road nearest the asked point
            int gateLine = -1;
            double gateT = 0.0, gateD = 1e18;
            for (std::size_t li = 0; li < cand.lines.size(); ++li) {
                const Line& l = cand.lines[li];
                if (const auto t = roadCrossing(l.a, l.b, (l.za + l.zb) / 2.0, roads)) {
                    const Vec2 g = lerp(l.a, l.b, *t);
                    const double dd = distance(g, road.pos);
                    if (dd < gateD) {
                        gateD = dd;
                        gateLine = static_cast<int>(li);
                        gateT = *t;
                    }
                }
            }
            lay.gateOnRoad = gateLine >= 0;
            if (gateLine < 0) {
                // no line crosses a road: the gate at the line point nearest the asked point
                for (std::size_t li = 0; li < cand.lines.size(); ++li) {
                    const Line& l = cand.lines[li];
                    const double len = std::max(1.0, distance(l.a, l.b));
                    const double t = std::clamp(dot(sub(road.pos, l.a), sub(l.b, l.a)) / (len * len), 0.0, 1.0);
                    const double dd = distance(lerp(l.a, l.b, t), road.pos);
                    if (dd < gateD) {
                        gateD = dd;
                        gateLine = static_cast<int>(li);
                        gateT = t;
                    }
                }
            }
            if (gateLine >= 0) {
                const Line& gl = cand.lines[static_cast<std::size_t>(gateLine)];
                lay.gate = lerp(gl.a, gl.b, gateT);
                lay.gateZ = gl.za + (gl.zb - gl.za) * gateT;
            }
            // the second gate of a ring (the road leaves it on the far side too)
            int gate2Line = -1;
            double gate2T = 0.0;
            if (cand.mode == "ring")
                for (std::size_t li = 0; li < cand.lines.size(); ++li) {
                    if (static_cast<int>(li) == gateLine) continue;
                    const Line& l = cand.lines[li];
                    if (const auto t = roadCrossing(l.a, l.b, po.z, roads);
                        t && distance(lerp(l.a, l.b, *t), lay.gate) > 300.0) {
                        gate2Line = static_cast<int>(li);
                        gate2T = *t;
                        break;
                    }
                }
            int budget = order.lineBudget;
            std::uint64_t part = 0;
            for (std::size_t li = 0; li < cand.lines.size() && blockItem && barrierItem; ++li) {
                const Line& l = cand.lines[li];
                const double len = distance(l.a, l.b);
                if (len < 1.0) continue;
                // cut out the gate(s)
                std::vector<std::pair<double, double>> parts{{0.0, len}};
                auto cutOut = [&](double t) {
                    const double c = t * len, h = gateGap / 2.0;
                    std::vector<std::pair<double, double>> next;
                    for (auto [s, e] : parts) {
                        if (c + h <= s || c - h >= e) {
                            next.push_back({s, e});
                            continue;
                        }
                        if (c - h > s) next.push_back({s, c - h});
                        if (c + h < e) next.push_back({c + h, e});
                    }
                    parts = next;
                };
                if (static_cast<int>(li) == gateLine) cutOut(gateT);
                if (static_cast<int>(li) == gate2Line) cutOut(gate2T);
                for (auto [s, e] : parts) {
                    // on the asphalt: the block pieces; off it: the barriers
                    const double stepL = 32.0;
                    double runStart = s;
                    bool runOnRoad = false;
                    bool first = true;
                    auto flush = [&](double from, double to, bool onRoad) {
                        if (to - from < 20.0 || budget <= 0) return;
                        const Vec2 pa = lerp(l.a, l.b, from / len), pb = lerp(l.a, l.b, to / len);
                        const double za = l.za + (l.zb - l.za) * from / len, zb = l.za + (l.zb - l.za) * to / len;
                        const auto& pool = onRoad ? (blocks.empty() ? barriers : blocks) : (barriers.empty() ? blocks : barriers);
                        // by the post's size: the higher the tier, the likelier the heavy pieces
                        const double pick = std::pow(h01(lay.seed, 71, part), 1.0 + 1.5 * std::max(0.0, po.stage));
                        const CampItem* it = pool.empty() ? (onRoad ? blockItem : barrierItem)
                                                          : pool[static_cast<std::size_t>(pick * pool.size()) % pool.size()];
                        bool boards = false;
                        if (!onRoad && (!woodItems.empty() || !junkItems.empty())) {
                            const int m = std::max(materialAt(pa), materialAt(pb));
                            const auto& mats = m == 1 ? woodItems : junkItems;
                            if (m > 0 && !mats.empty()) {
                                it = &mats[static_cast<std::size_t>(h01(lay.seed, 73, part) * mats.size()) % mats.size()];
                                boards = true;
                            }
                        }
                        const BarrierStyle st = style.forForm(it->form);
                        const std::size_t before = lay.line.size();
                        // a cut is open navmesh by its making: what world.bin's boxes put there
                        // (a tree's crown, a building's rough box) does not close it
                        static const std::vector<Footprint> none;
                        const auto& walls = cand.cut ? none : obstacles;
                        const double cov = layRuns(ground.empty() ? nullptr : &ground, pa, pb, za, zb, eh, *it, st,
                                                   mix(lay.seed + part), walls, budget, lay.line);
                        budget -= static_cast<int>(lay.line.size() - before);
                        if (boards) lay.boards += static_cast<int>(lay.line.size() - before);
                        lay.covered += cov;
                        lay.lineLength += to - from;
                        ++part;
                        // a strongpoint doubles the block on the asphalt: a second row just
                        // behind, its runs falling on the first row's joints
                        if (onRoad && po.stage >= 2.0 && budget > 0) {
                            const double len2 = distance(pa, pb);
                            if (len2 > 1.0) {
                                const Vec2 d2 = mul(sub(pb, pa), 1.0 / len2);
                                Vec2 toEnemy{-d2.y, d2.x};
                                if (dot(toEnemy, headingForward(eh)) < 0.0) toEnemy = mul(toEnemy, -1.0);
                                const double w2 = 2.0 * std::min(it->shape.halfX, it->shape.halfY);
                                const Vec2 off = mul(toEnemy, -1.3 * std::max(40.0, w2));
                                const Vec2 shift = mul(d2, 0.5 * std::max(it->shape.halfX, it->shape.halfY));
                                const std::size_t before2 = lay.line.size();
                                layRuns(ground.empty() ? nullptr : &ground, add(add(pa, off), shift), add(add(pb, off), shift), za, zb,
                                        eh, *it, st, mix(lay.seed + part + 977), walls, budget, lay.line);
                                budget -= static_cast<int>(lay.line.size() - before2);
                            }
                        }
                    };
                    for (double x = s; x <= e; x += stepL) {
                        const Vec2 p = lerp(l.a, l.b, x / len);
                        const double z = l.za + (l.zb - l.za) * x / len;
                        const bool onRoad = roadGap(p, z, roads) < 0.0;
                        if (first) {
                            runOnRoad = onRoad;
                            first = false;
                        } else if (onRoad != runOnRoad) {
                            flush(runStart, x, runOnRoad);
                            runStart = x;
                            runOnRoad = onRoad;
                        }
                    }
                    flush(runStart, e, runOnRoad);
                }
            }
            // the gate's cheeks: a sandbag each side of the gap, turned along the way through,
            // just behind the line (the way Bethesda's posts narrow a gate)
            if (barrierItem && lay.gateOnRoad && budget >= 2) {
                const PieceShape& bs = barrierItem->shape;
                const Vec2 back = headingForward(eh + 180.0), along = headingRight(eh);
                const double aside = gateGap / 2.0 + std::min(bs.halfX, bs.halfY) + 10.0;
                for (double sd : {1.0, -1.0}) {
                    const Vec2 p = add(add(lay.gate, mul(along, sd * aside)), mul(back, std::max(bs.halfX, bs.halfY) + 30.0));
                    PlannedPiece at;
                    at.pos = p;
                    at.heading = wrap(eh + 90.0);
                    at.z = lay.gateZ;
                    at.placed = true;
                    if (!ground.empty()) {
                        const GroundFit fit = fitToGround(ground, p, at.heading, lay.gateZ + 40.0, bs, roleTilt(CampRole::Barrier), 40.0);
                        if (fit.ok) {
                            at.z = fit.z;
                            at.pitch = fit.pitch;
                            at.roll = fit.roll;
                        }
                    }
                    lay.line.push_back({barrierItem->form, CampRole::Barrier, at, bs});
                    --budget;
                }
            }
            // watch posts behind the line where they see the approach
            if (watchCount > 0) {
                const CampItem* watch = firstOfRole(kit, CampRole::Watch);
                std::vector<std::pair<double, LaidPiece>> spots;
                const Vec2 back = headingForward(eh + 180.0);
                std::vector<Vec2> seeds{lay.gate};
                for (const auto& l : cand.lines) {
                    seeds.push_back(l.a);
                    seeds.push_back(l.b);
                }
                std::vector<Footprint> taken;
                for (const auto& lp : lay.line) taken.push_back(footAt(lp.at.pos, lp.at.heading, lp.at.z, lp.shape));
                for (std::size_t si = 0; si < seeds.size() && watch; ++si) {
                    for (double backBy : {200.0, 340.0}) {
                        for (double side : {-260.0, 0.0, 260.0}) {
                            const Vec2 p = add(add(seeds[si], mul(back, backBy)), mul(headingRight(eh), side));
                            if (distance(p, road.pos) > 1700.0) continue;
                            const double zr = lay.gateZ;
                            if (roadGap(p, zr, roads) < 60.0) continue;
                            const Footprint f = footAt(p, eh, zr, watch->shape);
                            bool clear = true;
                            for (const auto& o : obstacles)
                                if (solidAt(o, zr) && distance(o.center, f.center) < o.halfX + o.halfY + 400.0 &&
                                    overlaps(f, o, 8.0)) {
                                    clear = false;
                                    break;
                                }
                            for (const auto& o : taken)
                                if (clear && overlaps(f, o, 16.0)) clear = false;
                            if (!clear) continue;
                            PlannedPiece at;
                            at.pos = p;
                            at.heading = eh;
                            at.z = zr + watch->raise;
                            at.placed = true;
                            if (!ground.empty()) {
                                const GroundFit fit = fitToGround(ground, p, eh, zr + 60.0, watch->shape, 5.0, 30.0,
                                                                  levelTolerance(watch->shape));
                                if (!fit.ok) continue;
                                at.z = fit.z + watch->raise;
                            }
                            const double view = viewFrom(p, at.z, eh, obstacles);
                            spots.push_back({view, {watch->form, CampRole::Watch, at, watch->shape}});
                        }
                    }
                }
                std::stable_sort(spots.begin(), spots.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
                double viewSum = 0.0;
                for (const auto& [view, lp] : spots) {
                    if (static_cast<int>(lay.nests.size()) >= watchCount) break;
                    bool spaced = true;
                    for (const auto& n : lay.nests) spaced &= distance(n.at.pos, lp.at.pos) >= 380.0;
                    if (!spaced) continue;
                    lay.nests.push_back(lp);
                    viewSum += view;
                }
                // a short sandbag arc in front of each watch post, facing out
                if (barrierItem)
                    for (const auto& n : lay.nests) {
                        const PieceShape& bs = barrierItem->shape;
                        const double reach = std::max(n.shape.halfX, n.shape.halfY) + std::max(bs.halfX, bs.halfY) * 0.6 + 40.0;
                        for (double turn : {-38.0, 0.0, 38.0}) {
                            if (budget <= 0) break;
                            const double h = wrap(eh + turn);
                            const Vec2 p = add(n.at.pos, mul(headingForward(h), reach));
                            const double zr = n.at.z - std::max(0.0, firstOfRole(kit, CampRole::Watch)->raise);
                            const Footprint f = footAt(p, h, zr, bs);
                            bool clear = roadGap(p, zr, roads) > 0.0;
                            for (const auto& o : obstacles)
                                if (clear && solidAt(o, zr) && distance(o.center, f.center) < o.halfX + o.halfY + 200.0 &&
                                    overlaps(f, o, 0.0))
                                    clear = false;
                            if (!clear) continue;
                            PlannedPiece at;
                            at.pos = p;
                            at.heading = h;
                            at.z = zr;
                            at.placed = true;
                            if (!ground.empty()) {
                                const GroundFit fit = fitToGround(ground, p, h, zr + 40.0, bs, roleTilt(CampRole::Barrier), 40.0);
                                if (!fit.ok) continue;
                                at.z = fit.z;
                                at.pitch = fit.pitch;
                                at.roll = fit.roll;
                            }
                            lay.line.push_back({barrierItem->form, CampRole::Barrier, at, bs});
                            --budget;
                        }
                    }
                const double meanView = lay.nests.empty() ? 0.0 : viewSum / static_cast<double>(lay.nests.size());
                lay.terms.push_back({"watch sees", 8.0 * meanView});
                lay.terms.push_back({"watch missing", -3.0 * (watchCount - static_cast<int>(lay.nests.size()))});
            }
            const double closed = lay.lineLength > 1.0 ? lay.covered / lay.lineLength : 0.0;
            lay.terms.push_back({"closed", 40.0 * closed});
            lay.terms.push_back({"open left", -0.01 * std::max(0.0, lay.lineLength - lay.covered)});
            lay.terms.push_back({"gate on road", lay.gateOnRoad ? 10.0 : -25.0});
            lay.terms.push_back({"near the post", -8.0 * std::min(1.0, distance(lay.gate, road.pos) / 1600.0)});
            lay.terms.push_back({"short line", -6.0 * lay.lineLength / 1000.0});
            lay.terms.push_back({"pieces", -0.25 * static_cast<double>(lay.line.size())});
            if (const auto land = ground.landAt(lay.gate); land)
                if (const auto w = ground.waterAt(lay.gate); w && *land < *w && !ground.onSurface(lay.gate, lay.gateZ, 60.0).value_or(false))
                    lay.terms.push_back({"gate in water", -8.0});
            lay.score = 0.0;
            for (const auto& t : lay.terms) lay.score += t.value;
            layouts.push_back(std::move(lay));
        }
    }
    if (layouts.empty()) {
        out.why = "no candidate line";
        return out;
    }
    std::stable_sort(layouts.begin(), layouts.end(), [](const Layout& x, const Layout& y) { return x.score > y.score; });

    // 3. the men's camp behind the line, for the best few; the best overall wins
    struct Final {
        double score = -1e18;
        int layout = -1;
        CampPlan camp;
        std::vector<SearchTerm> terms;
    };
    Final best;
    std::vector<CampItem> campKit;
    CampOrder co;
    for (const auto& k : kit) {
        switch (k.role) {
            case CampRole::Block:
            case CampRole::Barrier:
            case CampRole::Watch: break;
            default: campKit.push_back(k);
        }
        switch (k.role) {
            case CampRole::Tent: ++co.tents; break;
            case CampRole::Bed: ++co.beds; break;
            case CampRole::Crate: ++co.crates; break;
            case CampRole::Work: ++co.workers; break;
            case CampRole::Table: ++co.tables; break;
            case CampRole::Seat: ++co.seats; break;
            case CampRole::Light: ++co.lights; break;
            case CampRole::Dressing: ++co.dressing; break;
            default: break;
        }
    }
    co.flag = firstOfRole(kit, CampRole::Flag) != nullptr;
    co.banners = static_cast<int>(allOfRole(kit, CampRole::WallFlag).size());  // what its kit asks for
    co.fire = firstOfRole(kit, CampRole::Fire) != nullptr;
    co.seed = po.seed;
    co.biome = po.biome;
    co.faction = po.faction;
    co.stage = po.stage;
    co.safeRear = po.safeRear;
    co.vignettes = po.vignettes;
    co.reach = 480.0;
    // the camp's back to a real wall, off the streets, banners on real walls only
    std::vector<Footprint> siteWalls, siteStreets;
    if (site) {
        siteWalls = site->wallShapesNear(road.pos, 2600.0);
        siteStreets = site->streetsNear(road.pos, 2600.0);
        co.walls = &siteWalls;
        co.streets = &siteStreets;
    }
    int wantedCamp = co.tents + co.beds + co.crates + co.workers + co.tables + co.seats + co.lights + co.dressing +
                     (co.flag ? 1 : 0) + (co.fire ? 1 : 0);
    const std::size_t finalists = std::min<std::size_t>(3, layouts.size());
    for (std::size_t li = 0; li < finalists; ++li) {
        const Layout& lay = layouts[li];
        const double eh = cands[static_cast<std::size_t>(lay.candidate)].enemyHeading;
        std::vector<Footprint> obs = obstacles;
        for (const auto& lp : lay.line) obs.push_back(footAt(lp.at.pos, lp.at.heading, lp.at.z, lp.shape));
        for (const auto& lp : lay.nests) obs.push_back(footAt(lp.at.pos, lp.at.heading, lp.at.z, lp.shape));
        Final f;
        f.layout = static_cast<int>(li);
        for (double backBy : {620.0, 880.0})
        for (double side : {1.0, -1.0}) {
            CampOrder o = co;
            o.center = add(add(lay.gate, mul(headingForward(eh), -backBy)), mul(headingRight(eh), side * (road.halfWidth + 260.0)));
            o.z = lay.gateZ;
            o.enemyHeading = eh;
            CampPlan cp = planCamp(ground, obs, roads, campKit, o, yards);
            if (!cp.ok) continue;
            int placed = 0, onRoad = 0;
            for (const auto& p : cp.pieces) {
                if (p.role == CampRole::WallFlag) continue;  // up on a wall: neither asked for (wantedCamp) nor in the way
                placed += p.at.placed ? 1 : 0;
                onRoad += p.at.placed && roadGap(p.at.pos, p.at.z, roads) < 0.0 ? 1 : 0;
            }
            // the road pieces world.bin knows miss crossings: a camp on the floor of a
            // road crossing is just as bad, so the ground under the core counts too
            const bool coreOnRoad = roadGap(cp.core, cp.coreZ, roads) < 60.0;
            const bool behind = dot(sub(cp.core, lay.gate), headingForward(eh)) < 0.0;
            std::vector<SearchTerm> terms{{"camp behind", behind ? 4.0 : -6.0},
                                          {"camp missing", -0.4 * std::max(0, wantedCamp - placed)},
                                          {"camp on road", -1.5 * onRoad - (coreOnRoad ? 6.0 : 0.0)}};
            double s = lay.score;
            for (const auto& t : terms) s += t.value;
            if (s > f.score) {
                f.score = s;
                f.camp = cp;
                f.terms = terms;
            }
        }
        if (f.score <= -1e17) {
            f.score = lay.score - 10.0;
            f.terms = {{"no camp ground", -10.0}};
        }
        if (f.score > best.score) best = f;
    }
    const Layout& win = layouts[static_cast<std::size_t>(best.layout)];
    const Candidate& wc = cands[static_cast<std::size_t>(win.candidate)];

    // 4. the plan: the tier's pieces first (by form and role), repeats after
    std::vector<bool> used(kit.size(), false);
    auto take = [&](std::uint32_t form, CampRole role, const PlannedPiece& at) {
        for (std::size_t i = 0; i < kit.size(); ++i)
            if (!used[i] && kit[i].form == form && kit[i].role == role) {
                used[i] = true;
                out.pieces[i] = at;
                return;
            }
        out.pieces.push_back(at);
        out.pieceForms.push_back(form);
    };
    for (const auto& lp : win.line) take(lp.form, lp.role, lp.at);
    for (const auto& lp : win.nests) {
        take(lp.form, lp.role, lp.at);
        out.watches.push_back({lp.at.pos, lp.at.z, lp.at.heading});
    }
    for (const auto& cp : best.camp.pieces)
        if (cp.at.placed) take(cp.form, cp.role, cp.at);
    out.wallSpares = best.camp.wallSpares;
    // ruined walls by the post patched the way Bethesda patched that very model (the boards it
    // nailed on it elsewhere, in the wall's own frame), the nearest first
    int repairs = 0;
    if (site && order.repairBudget > 0) {
        // any wall model Bethesda boarded up (windows of whole houses too), the ruined first
        std::vector<const SiteWall*> ruined;
        for (const auto* w : site->wallsNear(win.gate, 1100.0))
            if (site->templates.contains(w->base)) ruined.push_back(w);
        std::stable_sort(ruined.begin(), ruined.end(), [&](const SiteWall* a, const SiteWall* b) {
            if (a->ruined != b->ruined) return a->ruined;
            return distance(a->shape.center, win.gate) < distance(b->shape.center, win.gate);
        });
        for (std::size_t wi = 0; wi < ruined.size() && wi < 3 && repairs < order.repairBudget; ++wi) {
            const SiteWall* w = ruined[wi];
            const auto& examples = site->templates.at(w->base);
            const auto& ex = examples[static_cast<std::size_t>(h01(po.seed, 81, wi) * examples.size()) % examples.size()];
            const Vec2 r = headingRight(w->rot), u = headingForward(w->rot);
            for (const auto& rp : ex) {
                if (repairs >= order.repairBudget) break;
                if (std::abs(rp.scale - 1.0) > 0.05 || !rp.form) continue;  // a set piece cannot be scaled
                PlannedPiece at;
                at.placed = true;
                at.pos = add(w->origin, add(mul(r, rp.dx), mul(u, rp.dy)));
                at.z = w->z + rp.dz;
                at.heading = wrap(w->rot + rp.yaw);
                at.pitch = rp.angleX * order.tiltSignX;  // the DLL turns these back into the game's angles
                at.roll = rp.angleY * order.tiltSignY;
                out.pieces.push_back(at);
                out.pieceForms.push_back(rp.form);
                ++repairs;
            }
        }
    }
    int missing = 0;
    for (std::size_t i = 0; i < kit.size(); ++i)
        if (!used[i] && kit[i].role != CampRole::Block && kit[i].role != CampRole::Barrier) ++missing;
    out.missing = std::max(0, missing - best.camp.flagsSpaced);  // left out by kFlagSpacing: not missing
    out.gatePos = win.gate;
    out.gateZ = win.gateZ;
    out.facing = wc.enemyHeading;
    out.slide = dot(sub(win.gate, road.pos), headingForward(road.heading));
    out.passage = win.lineLength;
    out.core = best.camp.ok ? best.camp.core : add(win.gate, mul(headingForward(wc.enemyHeading), -500.0));
    for (const auto& w : out.watches) out.guards.push_back(w.pos);
    const Vec2 back = headingForward(wc.enemyHeading + 180.0), along = headingRight(wc.enemyHeading);
    out.guards.push_back(add(add(win.gate, mul(back, 120.0)), mul(along, gateGap * 0.6)));
    out.guards.push_back(add(add(win.gate, mul(back, 120.0)), mul(along, -gateGap * 0.6)));
    out.guards.push_back(add(out.core, mul(along, 220.0)));
    out.guards.push_back(add(out.core, mul(back, 320.0)));
    out.ok = true;
    if (report) {
        report->candidates = static_cast<int>(layouts.size());
        report->mode = wc.mode;
        report->score = best.score;
        report->lineLength = win.lineLength;
        report->closed = win.lineLength > 1.0 ? win.covered / win.lineLength : 0.0;
        report->linePieces = static_cast<int>(win.line.size());
        report->boards = win.boards;
        report->repairs = repairs;
        report->chosen = wc.cut ? *wc.cut : ChokeCut{};
        report->lines.clear();
        for (const auto& l : wc.lines) report->lines.push_back({l.a, l.b, l.za, l.zb, distance(l.a, l.b)});
        report->ranking.clear();
        for (std::size_t i = 0; i < std::min<std::size_t>(12, layouts.size()); ++i) {
            const Layout& l = layouts[i];
            const Candidate& c = cands[static_cast<std::size_t>(l.candidate)];
            char buf[96];
            std::snprintf(buf, sizeof buf, "%s%s line %.0f closed %.0f%% gate %s", c.mode.c_str(),
                          c.cut ? (" " + std::to_string(static_cast<int>(c.cut->axis)) + "/" + std::to_string(static_cast<int>(c.cut->r))).c_str() : "",
                          l.lineLength, l.lineLength > 1.0 ? 100.0 * l.covered / l.lineLength : 0.0, l.gateOnRoad ? "road" : "off");
            report->ranking.push_back({buf, l.score});
        }
        report->terms = win.terms;
        report->terms.insert(report->terms.end(), best.terms.begin(), best.terms.end());
    }
    return out;
}

}  // namespace dplc

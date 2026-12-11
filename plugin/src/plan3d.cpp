// The Places page's 3D view of a room (2026-12-05).
//
// A place's room (or its outside) is drawn from its static references, each its own model's .nif
// where the game places it (Data\DPLC\interiors\<site>.json, tools/esm/interiors.py): each model
// loaded with BSModelDB::Demand, copied for each piece, hung under one NiNode shown by the game's
// UI 3D renderer (Interface3D::Renderer, as the inspect view uses), screen-attached, in the page's
// plan box. Not the precombined meshes (_OC.nif): they hold only where the pieces go and draw
// nothing loaded alone. No cell is loaded and nothing in the world is touched.
//
// The camera looks down on the room "like an engineer": turned (yaw), tilted (pitch), zoomed
// and panned from the page, the floors above a cut hidden (each combined mesh by the height of
// its middle). The crew's things are projected with the renderer camera's frustum and drawn by
// the page over the 3D. Only mapped engine calls (IDs.h): BSModelDB::Demand, Interface3D
// Create / GetByName / SetViewport / lights / SetScreenAttached3D / Enable / Disable.

#include "plan3d.hpp"

#include "papyrus_internal.hpp"
#include "dplc/config.hpp"
#include "runtime.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace dplc::plugin::plan3d {

namespace {

constexpr float kDeg = 0.0174532925f;
constexpr float kViewRadius = 220.0f;   // the room fills this much of the screen-attached space
constexpr float kViewDepth = 650.0f;    // in front of the camera, at zoom 1
constexpr std::size_t kMaxMeshes = 3000;
constexpr int kOutside = -2;  // Open's door for the place's outside

struct Thing {
    float x = 0, y = 0, z = 0;
    int kind = -1;
    int ordinal = -1;
};

struct View {
    std::string site;
    std::uint32_t cell = 0;
    std::string name;
    bool outside = false;                 // the place's outside (else a room)
    // root (given to the renderer, no transform) > turn (the camera: turn, scale, the box's place)
    // > pivot (moves the place's middle to the turn's origin, so a turn the wrong way round
    // still keeps the place in view) > the parts; root > probe (a test model, Option "probe").
    RE::NiPointer<RE::NiNode> root;
    RE::NiNode* turn = nullptr;
    RE::NiNode* pivot = nullptr;
    RE::NiNode* probe = nullptr;
    RE::NiAVObject* probeOwn = nullptr;   // the probe's model when the database's own (given back on close)
    std::vector<RE::NiAVObject*> parts;   // children of pivot (held by it)
    std::vector<bool> cloned;             // each part ours (a copy) or the database's own
    std::vector<float> partZ;             // each one's middle height
    std::vector<float> floorZ;            // the heights the cut steps through
    int floorsShown = 0;                  // how many of floorZ are shown (all at first)
    float cx = 0, cy = 0, cz = 0, radius = 1000;
    float yaw = 30.0f, pitch = 55.0f, zoom = 1.0f, panX = 0, panY = 0;
    std::vector<Thing> things;
    std::vector<RE::NiPoint3> doors;      // outside: the place's doors, marked to go in
    std::vector<StuckGroup> stuck;        // damage nothing can cover (marked as such, kind -3)
    bool open = false;
};

View g_view;
std::string g_planSite;
RE::Interface3D::Renderer* g_renderer = nullptr;
bool g_transpose = true;   // the engine turns by the matrix's columns: built by rows, the view looked up from under the place (2026-12-05)
bool g_clone = true;       // show copies of the models (switched off from the console if they show nothing)
float g_rect[4] = {0, 0, 0, 0};  // the viewport last set (stage coordinates)
// What the view uses, each switchable from the console (Plan3DOption) to find what a crash
// comes from (2026-12-05: the game crashed right after the first outside opened, no frame
// logged). The first build after it starts from what was seen working in the console test:
// forward rendering, no viewport (the scene is centred in the plan's box by the camera), no
// terrain LOD; lights and copies on. (The "crashes" were the game frozen by the frame task, see
// Frame; none of these parts is known to be at fault.)
bool g_optDeferred = true;   // as the console test that showed the ship lit
bool g_optViewport = false;  // Renderer::SetViewport moves the menu's own movie (tried 2026-12-05: the window went off screen and the 3D filled it); the window masks the 3D round the box instead
bool g_optTerrain = true;   // the land round an outside (the game's terrain LOD)
bool g_optLights = true;
bool g_optProbe = false;  // the console test's ship at the box's middle (a check that the renderer draws)
bool g_optAA = false;     // the renderer's post anti-aliasing (smeared the view while it moved)
bool g_optBg = true;      // a plain dark background behind the 3D (0: the live world, as before)
bool g_optHud = false;    // the HUD shown while the view is open (tried 2026-12-05: no help)
int g_optMaxMeshes = 2500;  // pieces at most (the scene files hold the biggest first)
int g_frameNo = 0;
int g_cameraLogFrame = -1000;  // the frame the camera's move was last logged
// The last view's models, freed only when the next view closes: the renderer may still hold
// them for the frame it was drawing when the view closed.
RE::NiPointer<RE::NiNode> g_lastRoot;
float g_boxU = 0.5f, g_boxV = 0.5f;  // the plan box's middle on the screen (0..1), where the scene is put

// A copy of a model, made the way the engine copies one for each reference that shows it
// (NiObject's own virtual CreateClone, then ProcessClone on the source to tie up the copy's
// links): the model database keeps its own, and a model the world shows is never taken out of
// the world's scene. Null when the copy cannot be made.
RE::NiAVObject* CloneOf(RE::NiAVObject* a_src) {
    if (!a_src) return nullptr;
    RE::NiCloningProcess cp{};
    cp.copyType = RE::NiCloningProcess::CopyType::kCopyExact;
    cp.appendChar = '$';
    cp.scale = RE::NiPoint3{1.0f, 1.0f, 1.0f};
    RE::NiObject* copy = a_src->CreateClone(cp);
    if (!copy) return nullptr;
    a_src->ProcessClone(cp);
    return static_cast<RE::NiAVObject*>(copy);
}

// The game draws menus through its own UI 3D renderer ("FlatScreenModel", depth kButtonBarMenu),
// the window's tilt; ours at kStandard3DModel (as Container3D) showed nothing under the command
// window, not even an ordinary model (2026-12-05). Option "top": a renderer of ours above it.
bool g_optTop = false;

// A new node with a true identity transform. CommonLibF4's NiNode(n) does not run the game's own
// constructor, so local.rotate starts as zeros and squashes everything under it to a point (the
// 3D view drew nothing for a whole evening, 2026-12-05: a test model's world place logged as
// 604, 0, 0 for 0, 650, 0). NiMatrix3::IDENTITY in the library has every row (1, 0, 0): use
// MakeIdentity. The library is not ours to change.
// The decal shapes inside a copied model taken out of the view: the UI renderer draws them
// magenta (2026-12-06, still seen at Faneuil Hall after decal models were left out: the trash
// piles against walls carry a puddle decal of their own, PuddleTownDecal01). Only on our copy,
// never on the model the game itself uses. g_optGroundMats false also hides the landscape ground
// materials (DebrisGroundTile) for a test from the console. Returns how many shapes it hid.
bool g_optGroundMats = true;
int HideDecalShapes(RE::NiAVObject* a_obj) {
    if (!a_obj) return 0;
    int hidden = 0;
    if (auto* node = a_obj->IsNode()) {
        for (auto& child : node->children)
            if (child) hidden += HideDecalShapes(child.get());
        return hidden;
    }
    if (auto* geom = a_obj->IsGeometry()) {
        const auto* shader = geom->properties[1].get();
        if (!shader) return 0;
        std::string mat = shader->GetName().c_str() ? shader->GetName().c_str() : "";
        std::transform(mat.begin(), mat.end(), mat.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (mat.find("decal") != std::string::npos || (!g_optGroundMats && mat.find("landscape\\ground") != std::string::npos)) {
            geom->SetAppCulled(true);
            return 1;
        }
    }
    return 0;
}

RE::NiNode* NewNode(std::uint32_t a_children) {
    auto* n = new RE::NiNode(a_children);
    n->local.rotate.MakeIdentity();
    n->local.translate = RE::NiPoint3{0.0f, 0.0f, 0.0f};
    n->local.scale = 1.0f;
    n->world = n->local;
    return n;
}

RE::Interface3D::Renderer* GetRenderer() {
    static const RE::BSFixedString name("DPLCPlan3D");
    static const RE::BSFixedString nameTop("DPLCPlan3DTop");
    const auto& n = g_optTop ? nameTop : name;
    const auto depth = g_optTop ? RE::UI_DEPTH_PRIORITY::kButtonBarSupressingMenu : RE::UI_DEPTH_PRIORITY::kStandard3DModel;
    g_renderer = RE::Interface3D::Renderer::GetByName(n);
    if (!g_renderer) g_renderer = RE::Interface3D::Renderer::Create(n, depth, 60.0f, true);
    return g_renderer;
}

void LogRenderer(const char* a_what, const RE::Interface3D::Renderer* a_r) {
    if (!a_r) {
        Log(std::string("Plan3D: renderer ") + a_what + ": none");
        return;
    }
    char buf[300];
    std::snprintf(buf, sizeof(buf),
                  "Plan3D: renderer %s: depth %d enabled %d always %d bg %d screen %d post %d opacity %.2f clearDS %d deferred %d "
                  "screen3D %d offscreen3D %d target %d",
                  a_what, static_cast<int>(a_r->depth.get()), a_r->enabled, a_r->alwaysRenderWhenEnabled, static_cast<int>(a_r->bgmode.get()),
                  static_cast<int>(a_r->screenmode.get()), static_cast<int>(a_r->postfx.get()), a_r->opacityAlpha,
                  a_r->clearDepthStencilMainScreen, a_r->defRenderMainScreen, a_r->screenAttachedElementRoot ? 1 : 0,
                  a_r->offscreen3DEnabled, a_r->customRenderTarget);
    Log(buf);
}

// The camera's rows in the world: right, forward, up (screen-attached space: x right, y away
// from the eye, z up).
void Basis(const View& v, RE::NiPoint3& r, RE::NiPoint3& f, RE::NiPoint3& u) {
    const float yw = v.yaw * kDeg, pt = v.pitch * kDeg;
    f = {std::sin(yw) * std::cos(pt), std::cos(yw) * std::cos(pt), -std::sin(pt)};
    r = {std::cos(yw), -std::sin(yw), 0.0f};
    u = {r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x};
}

// The plan's box on the screen (0..1 across / down): the whole screen when the renderer's own
// viewport is set to the box, else the box the window gave (the scene put and sized into it).
float g_box[4] = {0.0f, 0.0f, 1.0f, 1.0f};

void Frustum(float& l, float& r, float& t, float& b) {
    l = -0.5774f;
    r = 0.5774f;
    t = 0.3248f;
    b = -0.3248f;  // 60 degrees across at 16:9
    if (g_renderer && g_renderer->nativeAspect) {
        const auto& fr = g_renderer->nativeAspect->viewFrustum;
        if (fr.right > fr.left && fr.top > fr.bottom && !fr.ortho) {
            l = fr.left;
            r = fr.right;
            t = fr.top;
            b = fr.bottom;
        }
    }
}

float Scale(const View& v) {
    const float frac = std::clamp(std::min(g_box[2] - g_box[0], g_box[3] - g_box[1]), 0.1f, 1.0f);
    return kViewRadius * frac / std::max(300.0f, v.radius);
}

// Where the scene's middle goes in screen-attached space: the box's middle, at the view depth.
RE::NiPoint3 BoxOffset(const View& v) {
    float l, r, t, b;
    Frustum(l, r, t, b);
    const float depth = kViewDepth / v.zoom;
    const float uc = (g_box[0] + g_box[2]) * 0.5f, vc = (g_box[1] + g_box[3]) * 0.5f;
    return {(l + uc * (r - l)) * depth, 0.0f, (t - vc * (t - b)) * depth};
}

RE::NiPoint3 Target(const View& v) {
    RE::NiPoint3 r, f, u;
    Basis(v, r, f, u);
    // panned on the ground: panX / panY are world units east / north of the place's middle
    return {v.cx + v.panX, v.cy + v.panY, v.cz};
}

// A room point in screen-attached space.
RE::NiPoint3 ToScreenSpace(const View& v, const RE::NiPoint3& p) {
    RE::NiPoint3 r, f, u;
    Basis(v, r, f, u);
    const RE::NiPoint3 t = Target(v);
    const RE::NiPoint3 d{p.x - t.x, p.y - t.y, p.z - t.z};
    const float s = Scale(v);
    const RE::NiPoint3 o = BoxOffset(v);
    return {o.x + s * (r.x * d.x + r.y * d.y + r.z * d.z), kViewDepth / v.zoom + s * (f.x * d.x + f.y * d.y + f.z * d.z),
            o.z + s * (u.x * d.x + u.y * d.y + u.z * d.z)};
}

void ApplyCamera() {
    View& v = g_view;
    if (!v.root) return;
    RE::NiPoint3 r, f, u;
    Basis(v, r, f, u);
    RE::NiMatrix3 m;
    m.entry[0] = {r.x, r.y, r.z, 0.0f};
    m.entry[1] = {f.x, f.y, f.z, 0.0f};
    m.entry[2] = {u.x, u.y, u.z, 0.0f};
    if (g_transpose) m = m.Transpose();
    const float s = Scale(v);
    const RE::NiPoint3 t = Target(v);
    const RE::NiPoint3 o = BoxOffset(v);
    if (v.turn && v.pivot) {
        v.turn->local.rotate = m;
        v.turn->local.scale = s;
        v.turn->local.translate = {o.x, kViewDepth / v.zoom, o.z};
        v.pivot->local.translate = {-t.x, -t.y, -t.z};
    }
    if (v.probe) v.probe->local.translate = {o.x, kViewDepth / v.zoom, o.z};
    // the floors above the cut hidden
    const float cut = v.floorZ.empty() || v.floorsShown >= static_cast<int>(v.floorZ.size())
                          ? 1e9f
                          : v.floorZ[static_cast<std::size_t>(std::max(0, v.floorsShown))];
    for (std::size_t i = 0; i < v.parts.size(); ++i) v.parts[i]->SetAppCulled(v.partZ[i] >= cut);
    // Only below the root: once the renderer holds the root it places it itself (the console test
    // that showed the ship never updated its root after handing it over; the view did, on every
    // move, and showed nothing, 2026-12-05). The root keeps the place it had when handed over.
    RE::NiUpdateData update{};
    if (v.root->parent) {
        if (v.turn) v.turn->Update(update);
        if (v.probe) v.probe->Update(update);
    } else {
        v.root->Update(update);
    }
}

// The heights where floors start: the combined meshes' middles bunched (a gap of 200+ units
// between bunches is a new storey).
std::vector<float> FloorsOf(std::vector<float> zs) {
    std::sort(zs.begin(), zs.end());
    std::vector<float> out;
    for (std::size_t i = 1; i < zs.size(); ++i)
        if (zs[i] - zs[i - 1] > 200.0f) out.push_back((zs[i] + zs[i - 1]) * 0.5f);
    return out;  // cut heights between storeys, low to high
}

}  // namespace

void SetPlanSite(const std::string& a_site) { g_planSite = a_site; }
const std::string& PlanSite() { return g_planSite; }

bool IsOpen() { return g_view.open; }

std::string Open(Scaleform::GFx::Movie* a_movie, int a_door, std::uint32_t a_cell, float a_x0, float a_y0, float a_x1, float a_y1) {
    View v;
    v.site = g_planSite;
    std::vector<std::string> lod;  // the outside's terrain LOD blocks (relative to Meshes\)
    struct DoneAdd {
        std::uint32_t base;
        float x, y, z, rxDeg, ryDeg, rzDeg, scale;
    };
    struct {
        std::vector<DoneAdd> add;          // what the crew put down (boards, covers, twins)
        std::vector<RE::NiPoint3> hide;    // where the game's piece was taken away
    } done;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        if (!rt.Loaded()) return "Not ready.";
        const SiteInteriors* si = rt.Interiors(v.site);
        if (!si) return "Nothing known of this place to show.";
        const InteriorCell* c = nullptr;
        if (a_door == kOutside) {  // the place's outside: its own ground in full, the land round it
            if (si->outside.pieces <= 0 && si->outsideLod.empty()) return "Nothing known of this place's outside.";
            c = &si->outside;
            v.outside = true;
            const Site* s = rt.Sim().site(v.site);
            v.name = (s ? s->name : v.site) + " (outside)";
            lod = si->outsideLod;
            for (const auto& d : si->doors) v.doors.push_back({static_cast<float>(d.pos.x), static_cast<float>(d.pos.y), static_cast<float>(d.z)});
        } else {
            std::uint32_t cell = a_cell;
            if (a_door >= 0 && static_cast<std::size_t>(a_door) < si->doors.size()) cell = si->doors[static_cast<std::size_t>(a_door)].cell;
            c = si->cell(cell);
            if (!c && !si->cells.empty()) c = &si->cells.front();
            if (!c) return "No rooms known for this place.";
            v.cell = c->form;
            v.name = c->name;
        }
        v.cx = static_cast<float>((c->box[0] + c->box[3]) * 0.5);
        v.cy = static_cast<float>((c->box[1] + c->box[4]) * 0.5);
        v.cz = static_cast<float>(c->box[2]);
        v.radius = static_cast<float>(0.5 * std::hypot(c->box[3] - c->box[0], c->box[4] - c->box[1]));
        const auto& sim = rt.Sim();
        for (const auto& e : rt.Flags()) {
            if (e.restoreKind < 0 || e.siteId != v.site || !(v.outside ? !e.interior : (e.interior && e.cellForm == v.cell))) continue;
            v.things.push_back({static_cast<float>(e.x), static_cast<float>(e.y), static_cast<float>(e.z), e.restoreKind, e.restoreOrdinal});
            // what the crew has done shows in the 3D as it is in the world (2026-12-06: a hole
            // boarded over in the game still showed open here): what it put down drawn, the
            // game's piece it took away (debris, a swapped fitting) left out
            if (e.restoreOrdinal < 0 || !sim.restoredItem(e.siteId, e.restoreKind, e.restoreOrdinal)) continue;
            if (e.swap) done.hide.push_back({static_cast<float>(e.x), static_cast<float>(e.y), static_cast<float>(e.z)});
            if (e.cleanForm != 0u)
                done.add.push_back({e.cleanForm, static_cast<float>(e.x), static_cast<float>(e.y), static_cast<float>(e.z),
                                    static_cast<float>(e.rx), static_cast<float>(e.ry), static_cast<float>(e.rz), static_cast<float>(e.scale)});
        }
    }
    // (a room the player is in opens too: every piece is a copy of its model, nothing is taken
    // from the world)

    // the pieces: the site's scene file, read now (some 80 KB; not kept)
    const auto readStarted = std::chrono::steady_clock::now();
    SiteScene scene;
    {
        std::ifstream f(std::filesystem::path("Data") / "DPLC" / "interiors" / (v.site + ".json"), std::ios::binary);
        if (f) {
            std::ostringstream ss;
            ss << f.rdbuf();
            ConfigReport rep;
            if (!loadSiteScene(ss.str(), scene, rep)) Log("Plan3D: the scene file of " + v.site + " did not read");
            for (const auto& w : rep.warnings) Log("Plan3D: " + w);
        } else {
            Log("Plan3D: no scene file for " + v.site + " (Data\\DPLC\\interiors\\" + v.site + ".json)");
        }
    }
    const std::vector<ScenePiece>* pieces = v.outside ? &scene.outside : scene.cell(v.cell);
    if (v.outside)
        v.stuck = scene.stuckOutside;
    else if (const auto* g = scene.stuck(v.cell))
        v.stuck = *g;
    const std::size_t want = pieces ? std::min(pieces->size(), static_cast<std::size_t>(std::max(0, g_optMaxMeshes))) : 0;
    Close();  // the view before goes only now: a view that cannot open leaves it as it was
    auto* renderer = GetRenderer();
    if (!renderer) return "The 3D view is not available.";
    v.root.reset(NewNode(2));
    v.turn = NewNode(1);
    v.pivot = NewNode(static_cast<std::uint32_t>(want + lod.size() + done.add.size()));
    v.root->AttachChild(v.turn, true);
    v.turn->AttachChild(v.pivot, true);
    RE::BSModelDB::DBTraits::ArgsType args{};
    args.loadLevel = 0;
    args.prepareAfterLoad = 1;
    args.useErrorMarker = 0;
    args.performProcess = 1;
    args.loadTextures = 1;
    int failed = 0, copies = 0;
    const auto* player = RE::PlayerCharacter::GetSingleton();
    const auto* playerCell = player ? player->GetParentCell() : nullptr;
    const bool playerIndoors = playerCell && playerCell->IsInterior();
    const auto started = std::chrono::steady_clock::now();
    // Each piece: a copy of its model (one model serves many pieces) under a node placed as the
    // game places the reference (angles in radians, x then y then z).
    std::unordered_map<std::uint32_t, RE::NiPointer<RE::NiNode>> models;
    int hidden = 0, added = 0, decalShapes = 0;
    for (std::size_t i = 0; i < want; ++i) {
        const ScenePiece& pc = (*pieces)[i];
        bool takenAway = false;
        for (const auto& h : done.hide) {
            const float dx = static_cast<float>(pc.x) - h.x, dy = static_cast<float>(pc.y) - h.y, dz = static_cast<float>(pc.z) - h.z;
            if (dx * dx + dy * dy + dz * dz < 4.0f) {
                takenAway = true;
                break;
            }
        }
        if (takenAway) {
            ++hidden;
            continue;
        }
        auto it = models.find(pc.model);
        if (it == models.end()) {
            RE::NiPointer<RE::NiNode> model;
            RE::BSModelDB::Demand(("Meshes\\" + scene.models[pc.model]).c_str(), &model, args);
            it = models.emplace(pc.model, model).first;
        }
        RE::NiAVObject* copy = it->second ? CloneOf(it->second.get()) : nullptr;
        if (!copy) {
            ++failed;
            continue;
        }
        decalShapes += HideDecalShapes(copy);
        RE::NiNode* at = NewNode(1);
        at->local.translate = RE::NiPoint3{static_cast<float>(pc.x), static_cast<float>(pc.y), static_cast<float>(pc.z)};
        at->local.rotate.FromEulerAnglesXYZ(static_cast<float>(pc.rx), static_cast<float>(pc.ry), static_cast<float>(pc.rz));
        at->local.scale = static_cast<float>(pc.scale);
        at->AttachChild(copy, true);
        v.pivot->AttachChild(at, true);
        v.parts.push_back(at);
        v.cloned.push_back(true);
        v.partZ.push_back(static_cast<float>(pc.z));
        ++copies;
    }
    // what the crew put down, each the model of the base it placed (lights have none)
    for (const auto& d : done.add) {
        auto* form = RE::TESForm::GetFormByID(d.base);
        const auto* tm = form ? form->As<RE::TESModel>() : nullptr;
        const char* path = tm ? tm->GetModel() : nullptr;
        if (!path || !*path) continue;
        RE::NiPointer<RE::NiNode> model;
        RE::BSModelDB::Demand((std::string("Meshes\\") + path).c_str(), &model, args);
        RE::NiAVObject* copy = model ? CloneOf(model.get()) : nullptr;
        if (!copy) {
            ++failed;
            continue;
        }
        decalShapes += HideDecalShapes(copy);
        RE::NiNode* at = NewNode(1);
        at->local.translate = RE::NiPoint3{d.x, d.y, d.z};
        at->local.rotate.FromEulerAnglesXYZ(d.rxDeg * kDeg, d.ryDeg * kDeg, d.rzDeg * kDeg);
        at->local.scale = d.scale > 0.05f ? d.scale : 1.0f;
        at->AttachChild(copy, true);
        v.pivot->AttachChild(at, true);
        v.parts.push_back(at);
        v.cloned.push_back(true);
        v.partZ.push_back(d.z);
        ++copies;
        ++added;
    }
    if (hidden > 0 || added > 0)
        Log("Plan3D: the crew's work shown: " + std::to_string(added) + " things put down, " + std::to_string(hidden) + " pieces taken away");
    if (decalShapes > 0) Log("Plan3D: " + std::to_string(decalShapes) + " decal shapes left out of the copies");
    // the land round an outside: the game's terrain LOD blocks (already in world places)
    if (g_optTerrain)
        for (const auto& m : lod) {
            RE::NiPointer<RE::NiNode> model;
            RE::BSModelDB::Demand(("Meshes\\" + m).c_str(), &model, args);
            RE::NiAVObject* copy = model ? CloneOf(model.get()) : nullptr;
            if (!copy) {
                ++failed;
                continue;
            }
            v.pivot->AttachChild(copy, true);
            v.parts.push_back(copy);
            v.cloned.push_back(true);
            v.partZ.push_back(-1e9f);  // the ground: never cut away
            ++copies;
        }
    Log("Plan3D: " + std::to_string(models.size()) + " models for " + std::to_string(want) + " pieces (scene read in " +
        std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(started - readStarted).count()) + " ms)");
    const long long loadMs =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
    if (v.parts.empty() && !g_optProbe) return v.outside ? "The outside's pieces did not load." : "The room's pieces did not load.";
    if (g_optProbe) {  // the model the console test showed (Plan3DTest), as it showed it, at the box's middle
        RE::NiPointer<RE::NiNode> ship;
        RE::BSModelDB::Demand("Meshes\\Architecture\\USSConstitution\\Constitution01.nif", &ship, args);
        RE::NiAVObject* shown = nullptr;
        if (ship) {
            shown = g_clone ? CloneOf(ship.get()) : nullptr;
            if (!shown && playerIndoors) {
                shown = ship.get();  // the database's own, as the console test: given back on close
                v.probeOwn = shown;
            }
        }
        if (shown) {
            v.probe = NewNode(1);
            v.probe->AttachChild(shown, true);
            v.probe->local.scale = 0.05f;
            v.root->AttachChild(v.probe, true);
            Log(std::string("Plan3D: probe ship added (") + (v.probeOwn ? "the database's own" : "a copy") + ")");
        } else {
            Log("Plan3D: probe ship not added");
        }
    }
    RE::NiUpdateData update{};
    v.root->Update(update);
    {  // where the models are in the world (the turn and pivot still at rest): should be round the place
        const auto& b = v.pivot->worldBound;
        char buf[200];
        std::snprintf(buf, sizeof(buf), "Plan3D: models round %.0f, %.0f, %.0f (radius %.0f); the place's middle %.0f, %.0f, %.0f",
                      b.center.x, b.center.y, b.center.z, b.fRadius, v.cx, v.cy, v.cz);
        Log(buf);
    }
    if (!v.outside) v.floorZ = FloorsOf(v.partZ);  // outside: no storeys to cut through
    v.floorsShown = static_cast<int>(v.floorZ.size());  // every storey at first
    Log("Plan3D: " + std::to_string(v.parts.size()) + " meshes in " + std::to_string(loadMs) + " ms, " + std::to_string(copies) +
        " shown as copies");
    v.open = true;
    g_view = std::move(v);
    Log("Plan3D: step camera");
    if (!g_optViewport) {
        g_box[0] = 0.0f;  // the window gives its box on its next frame
        g_box[1] = 0.0f;
        g_box[2] = 1.0f;
        g_box[3] = 1.0f;
    }
    ApplyCamera();
    {  // in front of the eye now: should be about (0, 650, 0), radius about 220
        const auto& b = g_view.turn->worldBound;
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Plan3D: in view round %.0f, %.0f, %.0f (radius %.0f), scale %.4f", b.center.x, b.center.y,
                      b.center.z, b.fRadius, g_view.turn->local.scale);
        Log(buf);
    }
    if (g_optViewport && a_movie && a_x1 > a_x0 && a_y1 > a_y0) {
        Log("Plan3D: step viewport");
        RE::NiRect<float> area{a_x0, a_x1, a_y0, a_y1};
        renderer->SetViewport(*a_movie, area);
        g_rect[0] = a_x0;
        g_rect[1] = a_y0;
        g_rect[2] = a_x1;
        g_rect[3] = a_y1;
    }
    Log("Plan3D: step attach");
    renderer->MainScreen_SetScreenAttached3D(g_view.root.get());
    renderer->MainScreen_SetUseDeferredRenderer(g_optDeferred);
    renderer->MainScreen_ClearLights();
    if (g_optLights) {
    Log("Plan3D: step lights");
    renderer->MainScreen_AddPointLight(RE::NiPoint3{-400.0f, 100.0f, 600.0f}, RE::NiColor{1.0f, 0.96f, 0.88f}, 4000.0f, 2.2f);
    renderer->MainScreen_AddPointLight(RE::NiPoint3{500.0f, 300.0f, 200.0f}, RE::NiColor{0.65f, 0.7f, 0.8f}, 4000.0f, 1.2f);
    }
    Log("Plan3D: step enable (deferred " + std::to_string(g_optDeferred) + ", lights " + std::to_string(g_optLights) +
        ", viewport " + std::to_string(g_optViewport) + ", terrain " + std::to_string(g_optTerrain) + ", copies " + std::to_string(g_clone) + ")");
    // behind the place: a plain dark ground, not the world where the player stands (the window
    // masks it round the box)
    renderer->MainScreen_SetBackgroundMode(g_optBg ? RE::Interface3D::BackgroundMode::kSolidColor : RE::Interface3D::BackgroundMode::kLive);
    renderer->Offscreen_SetBackgroundColor(RE::NiColorA{0.05f, 0.06f, 0.07f, 1.0f});
    // no temporal anti-aliasing on the view: it smeared the picture while it moved (2026-12-05)
    renderer->MainScreen_SetPostAA(g_optAA);
    renderer->Enable(true);
    LogRenderer(g_optTop ? "ours (top)" : "ours", renderer);
    LogRenderer("FlatScreenModel", RE::Interface3D::Renderer::GetByName(RE::BSFixedString("FlatScreenModel")));
    if (g_optHud) {  // the only state a model was seen in: the HUD open (the window hides it)
        if (auto* queue = RE::UIMessageQueue::GetSingleton()) queue->AddMessage(RE::BSFixedString("HUDMenu"), RE::UI_MESSAGE_TYPE::kShow);
        Log("Plan3D: HUD shown with the view");
    }
    if (auto* ui = RE::UI::GetSingleton()) {  // the open menus, to set beside the HUD's
        for (const auto& m : ui->menuStack) {
            if (!m) continue;
            char buf[220];
            std::snprintf(buf, sizeof(buf), "Plan3D: menu open %s: flags 0x%X depth %d renderer '%s'", m->menuName.c_str(),
                          m->menuFlags.underlying(), static_cast<int>(m->depthPriority), m->customRendererName.c_str());
            Log(buf);
        }
    }
    g_frameNo = 0;
    g_cameraLogFrame = -1000;
    Log("Plan3D: " + g_view.site + " room " + g_view.name + ": " + std::to_string(g_view.parts.size()) + " meshes (" +
        std::to_string(failed) + " failed), " + std::to_string(g_view.things.size()) + " things, " +
        std::to_string(g_view.floorZ.size() + 1) + " floors, view " + std::to_string(static_cast<int>(a_x0)) + "," +
        std::to_string(static_cast<int>(a_y0)) + "-" + std::to_string(static_cast<int>(a_x1)) + "," + std::to_string(static_cast<int>(a_y1)));
    if (g_renderer) {
        const auto* cam = g_renderer->nativeAspect.get();
        if (cam) {
            char buf[160];
            std::snprintf(buf, sizeof(buf), "Plan3D: camera frustum l %.3f r %.3f t %.3f b %.3f n %.1f f %.1f, port %.2f %.2f %.2f %.2f",
                          cam->viewFrustum.left, cam->viewFrustum.right, cam->viewFrustum.top, cam->viewFrustum.bottom,
                          cam->viewFrustum.near, cam->viewFrustum.far, cam->port.left, cam->port.right, cam->port.top, cam->port.bottom);
            Log(buf);
        }
    }
    return "";
}

void Close() {
    const bool wasOpen = g_view.open;
    if (wasOpen) Log("Plan3D: close at frame " + std::to_string(g_frameNo) + ": step disable");
    if (g_renderer && g_view.open) {
        g_renderer->Disable();
        g_renderer->MainScreen_SetScreenAttached3D(nullptr);
        g_renderer->MainScreen_ClearLights();
    }
    if (g_view.root) {
        if (wasOpen) Log("Plan3D: close: step detach");
        // the database's own models go back to it as they were (our copies go with the root)
        for (std::size_t i = 0; i < g_view.parts.size(); ++i) {
            if (i < g_view.cloned.size() && g_view.cloned[i]) continue;
            g_view.parts[i]->SetAppCulled(false);
            if (g_view.pivot) g_view.pivot->DetachChild(g_view.parts[i]);
        }
        if (g_view.probe && g_view.probeOwn) g_view.probe->DetachChild(g_view.probeOwn);
        if (wasOpen) Log("Plan3D: close: step free the view before");
        g_lastRoot = std::move(g_view.root);  // the one before it is freed here
    }
    g_view = View{};
    if (wasOpen) Log("Plan3D: closed");
}

void Camera(float a_dYaw, float a_dPitch, float a_zoom, float a_panX, float a_panY) {
    View& v = g_view;
    if (!v.open) return;
    v.yaw = std::fmod(v.yaw + a_dYaw + 360.0f, 360.0f);
    v.pitch = std::clamp(v.pitch + a_dPitch, 15.0f, 89.0f);
    if (a_zoom > 0.0f) v.zoom = std::clamp(v.zoom * a_zoom, 0.4f, 12.0f);
    // a pan in fractions of the box: the ground under the mouse follows it. The world the box
    // shows at the place's middle: its width in camera space over the scene's scale; up the
    // screen the ground is foreshortened by the tilt. Kept in world units so a turn does not
    // move the place (it was in the camera's own axes, and divided by the zoom twice).
    if (a_panX != 0.0f || a_panY != 0.0f) {
        RE::NiPoint3 r, f, u;
        Basis(v, r, f, u);
        float l, rr, t, b;
        Frustum(l, rr, t, b);
        const float depth = kViewDepth / v.zoom, s = std::max(1e-6f, Scale(v));
        const float wide = (rr - l) * depth * std::max(0.05f, g_box[2] - g_box[0]) / s;
        const float high = (t - b) * depth * std::max(0.05f, g_box[3] - g_box[1]) / s / std::max(0.25f, std::sin(v.pitch * kDeg));
        const float fl = std::max(0.001f, std::hypot(f.x, f.y));
        const float rl = std::max(0.001f, std::hypot(r.x, r.y));
        v.panX += r.x / rl * a_panX * wide + f.x / fl * a_panY * high;
        v.panY += r.y / rl * a_panX * wide + f.y / fl * a_panY * high;
        const float reach = 1.5f * std::max(300.0f, v.radius);
        const float d = std::hypot(v.panX, v.panY);
        if (d > reach) {
            v.panX *= reach / d;
            v.panY *= reach / d;
        }
    }
    ApplyCamera();
}

void Floors(int a_step) {
    View& v = g_view;
    if (!v.open) return;
    const int all = static_cast<int>(v.floorZ.size());
    if (a_step == 0)  // the page's button: one storey fewer each press, then all again
        v.floorsShown = v.floorsShown <= 0 ? all : v.floorsShown - 1;
    else
        v.floorsShown = std::clamp(v.floorsShown + a_step, 0, all);
    ApplyCamera();
}

std::vector<float> Marks() {
    std::vector<float> out;
    const View& v = g_view;
    if (!v.open) return out;
    float l, r, t, b;
    Frustum(l, r, t, b);
    // the screen point (0..1) into the box (0..1)
    const float bw = std::max(0.01f, g_box[2] - g_box[0]), bh = std::max(0.01f, g_box[3] - g_box[1]);
    auto toBoxU = [&](float u) { return (u - g_box[0]) / bw; };
    auto toBoxV = [&](float w) { return (w - g_box[1]) / bh; };
    const float cut = v.floorZ.empty() || v.floorsShown >= static_cast<int>(v.floorZ.size())
                          ? 1e9f
                          : v.floorZ[static_cast<std::size_t>(std::max(0, v.floorsShown))];
    std::vector<int> states;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        const RestorePlace* p = rt.Loaded() ? rt.Sim().restorePlace(v.site) : nullptr;
        const RestoreItemId next = p ? rt.Sim().nextRestoreItem(*p) : RestoreItemId{};
        for (const auto& th : v.things) {
            int st = 0;
            if (p) {
                if (p->isBack(th.kind, th.ordinal)) st = 2;
                else if (next.kind == th.kind && next.ordinal == th.ordinal) st = 1;
                else if (p->isSkipped(th.kind, th.ordinal)) st = 3;
                else if (std::find(p->first.begin(), p->first.end(), RestoreItemId{th.kind, th.ordinal}) != p->first.end()) st = 4;
            }
            states.push_back(st);
        }
    }
    for (std::size_t i = 0; i < v.things.size(); ++i) {
        const auto& th = v.things[i];
        const RE::NiPoint3 c = ToScreenSpace(v, {th.x, th.y, th.z + 40.0f});
        const bool front = c.y > 1.0f;
        const float u = front ? toBoxU((c.x / c.y - l) / (r - l)) : -1.0f;
        const float w = front ? toBoxV((t - c.z / c.y) / (t - b)) : -1.0f;
        const bool shown = front && th.z < cut && u >= 0.0f && u <= 1.0f && w >= 0.0f && w <= 1.0f;
        out.insert(out.end(), {u, w, shown ? 1.0f : 0.0f, static_cast<float>(th.kind), static_cast<float>(states[i])});
    }
    // outside: the doors, kind -2 and the door's number for the state (a click goes in)
    for (std::size_t d = 0; d < v.doors.size(); ++d) {
        const RE::NiPoint3 c = ToScreenSpace(v, {v.doors[d].x, v.doors[d].y, v.doors[d].z + 120.0f});
        const bool front = c.y > 1.0f;
        const float u = front ? toBoxU((c.x / c.y - l) / (r - l)) : -1.0f;
        const float w = front ? toBoxV((t - c.z / c.y) / (t - b)) : -1.0f;
        const bool shown = front && u >= 0.0f && u <= 1.0f && w >= 0.0f && w <= 1.0f;
        out.insert(out.end(), {u, w, shown ? 1.0f : 0.0f, -2.0f, static_cast<float>(d)});
    }
    // damage nothing can cover: kind -3, its pieces for the state (the page says it cannot be done)
    for (const auto& g : v.stuck) {
        const RE::NiPoint3 c = ToScreenSpace(v, {static_cast<float>(g.x), static_cast<float>(g.y), static_cast<float>(g.z) + 30.0f});
        const bool front = c.y > 1.0f;
        const float u = front ? toBoxU((c.x / c.y - l) / (r - l)) : -1.0f;
        const float w = front ? toBoxV((t - c.z / c.y) / (t - b)) : -1.0f;
        const bool shown = front && static_cast<float>(g.z) < cut && u >= 0.0f && u <= 1.0f && w >= 0.0f && w <= 1.0f;
        out.insert(out.end(), {u, w, shown ? 1.0f : 0.0f, -3.0f, static_cast<float>(g.pieces)});
    }
    return out;
}

std::string Caption() {
    const View& v = g_view;
    if (!v.open) return "";
    const int floors = static_cast<int>(v.floorZ.size()) + 1;
    std::string s = v.name;
    if (floors > 1) s += "  (floors shown: " + std::to_string(v.floorsShown + 1) + " of " + std::to_string(floors) + ")";
    return s;
}

std::vector<int> Thing(int a_index) {
    const View& v = g_view;
    if (!v.open || a_index < 0 || static_cast<std::size_t>(a_index) >= v.things.size()) return {};
    const auto& th = v.things[static_cast<std::size_t>(a_index)];
    return {th.kind, th.ordinal};
}

int ThingCount() { return g_view.open ? static_cast<int>(g_view.things.size()) : 0; }

std::string OpenOutsideFromPage() { return OpenFromPage(kOutside); }

// Console: one of the view's parts on (1) / off (0): "deferred", "viewport", "terrain", "lights",
// "copies", or "meshes" (how many at most). Takes effect on the next open.
std::string Option(const std::string& a_name, int a_value) {
    const bool on = a_value != 0;
    if (a_name == "deferred") g_optDeferred = on;
    else if (a_name == "viewport") g_optViewport = on;
    else if (a_name == "terrain") g_optTerrain = on;
    else if (a_name == "groundmats") g_optGroundMats = on;  // 0: shapes with landscape ground materials hidden too
    else if (a_name == "lights") g_optLights = on;
    else if (a_name == "probe") g_optProbe = on;
    else if (a_name == "top") g_optTop = on;
    else if (a_name == "hud") g_optHud = on;
    else if (a_name == "bg") g_optBg = on;
    else if (a_name == "aa") g_optAA = on;
    else if (a_name == "copies") g_clone = on;
    else if (a_name == "meshes") g_optMaxMeshes = std::clamp(a_value, 0, static_cast<int>(kMaxMeshes));  // 0: the probe alone
    else return "Plan3D options: deferred, viewport, terrain, lights, copies, probe, top, hud, bg, aa (0/1), meshes (count)";
    const std::string s = "Plan3D option " + a_name + " = " + std::to_string(a_value) + " (next open)";
    Log(s);
    return s;
}

bool IsOutside() { return g_view.open && g_view.outside; }

std::string ViewSite() { return g_view.open ? g_view.site : std::string(); }

// Console: shows the database's own models instead of copies (if the copies show nothing).
void FlipClone() {
    g_clone = !g_clone;
    Log(std::string("Plan3D: models shown as copies ") + (g_clone ? "on" : "off (rooms only; an outside needs copies)"));
}

// Console: flips the camera's turn if it turns the wrong way in game (one switch, logged).
void FlipTranspose() {
    g_transpose = !g_transpose;
    Log(std::string("Plan3D: rotation transposed ") + (g_transpose ? "on" : "off"));
    ApplyCamera();
}

// ---------------------------------------------------------------- driven from the DLL
//
// F4SE does not put its object in the command window (DPLC.log: "f4se seen: False" on every
// open), so the page cannot call in. The page sets plain values on its root instead, and the
// DLL reads them: root1.insideX0..Y1 (the plan's box on the stage, set before the door click
// is sent), root1.insideDYaw / insideDPitch / insidePanX / insidePanY (summed since the last
// frame, put back to 0 here), root1.insideZoom (a factor, put back to 1), root1.insideClose.
// Each frame (an F4SE UI task, the window's own thread) the camera moves and the marks go to
// root1.InsideMarks([u, v, shown, kind, state, ...]). The next frame's task goes by way of the
// main thread's queue (NextFrameUI): put straight back on the UI queue it ran again at once and
// the game froze (2026-12-05, taken for a crash twice).

namespace {

std::atomic<bool> g_frames{false};
RunawayGuard g_runaway;

Scaleform::GFx::Movie* MenuMovie() {
    auto* ui = RE::UI::GetSingleton();
    if (!ui) return nullptr;
    const auto menu = ui->GetMenu(RE::BSFixedString("DPLCMenu"));
    return menu ? menu->uiMovie.get() : nullptr;
}

double Var(Scaleform::GFx::Movie* a_movie, const char* a_path, double a_def) {
    Scaleform::GFx::Value v;
    if (a_movie->GetVariable(&v, a_path) && v.IsNumber()) return v.GetNumber();
    return a_def;
}

void Frame() {
    if (!g_view.open) {
        g_frames = false;
        return;
    }
    auto* movie = MenuMovie();
    if (!movie) {
        Close();
        g_frames = false;
        return;
    }
    Scaleform::GFx::Value closing;
    if (movie->GetVariable(&closing, "root1.insideClose") && closing.IsBoolean() && closing.GetBoolean()) {
        movie->SetVariable("root1.insideClose", Scaleform::GFx::Value(false));
        Close();
        g_frames = false;
        return;
    }
    ++g_frameNo;
    if (g_frameNo == 1 || g_frameNo == 2 || g_frameNo == 10 || g_frameNo == 120 || g_frameNo % 600 == 0)
        Log("Plan3D: frame " + std::to_string(g_frameNo));
    if ((g_frameNo == 2 || g_frameNo == 120) && g_view.root) {  // where the renderer holds the root
        const auto* rt = g_view.root.get();
        char buf[260];
        std::snprintf(buf, sizeof(buf), "Plan3D: root parent %s, root world %.0f,%.0f,%.0f x%.3f; probe world %.0f,%.0f,%.0f x%.3f",
                      rt->parent ? "set" : "none", rt->world.translate.x, rt->world.translate.y, rt->world.translate.z, rt->world.scale,
                      g_view.probe ? g_view.probe->world.translate.x : 0.0f, g_view.probe ? g_view.probe->world.translate.y : 0.0f,
                      g_view.probe ? g_view.probe->world.translate.z : 0.0f, g_view.probe ? g_view.probe->world.scale : 0.0f);
        Log(buf);
    }
    if (g_frameNo == 10 || g_frameNo == 120) {  // what the window gave: the box (stage pixels and fractions)
        char buf[200];
        std::snprintf(buf, sizeof(buf), "Plan3D: window box %.0f,%.0f-%.0f,%.0f fractions %.3f,%.3f-%.3f,%.3f",
                      Var(movie, "root1.insideX0", -1.0), Var(movie, "root1.insideY0", -1.0), Var(movie, "root1.insideX1", -1.0),
                      Var(movie, "root1.insideY1", -1.0), Var(movie, "root1.insideU0", -1.0), Var(movie, "root1.insideV0", -1.0),
                      Var(movie, "root1.insideU1", -1.0), Var(movie, "root1.insideV1", -1.0));
        Log(buf);
    }
    // no viewport: the box (0..1 of the screen, set by the window) the scene is put into
    if (!g_optViewport) {
        const float u0 = static_cast<float>(Var(movie, "root1.insideU0", 0.0)), v0 = static_cast<float>(Var(movie, "root1.insideV0", 0.0));
        const float u1 = static_cast<float>(Var(movie, "root1.insideU1", 1.0)), v1 = static_cast<float>(Var(movie, "root1.insideV1", 1.0));
        if (u1 > u0 && v1 > v0 && (u0 != g_box[0] || v0 != g_box[1] || u1 != g_box[2] || v1 != g_box[3])) {
            g_box[0] = u0;
            g_box[1] = v0;
            g_box[2] = u1;
            g_box[3] = v1;
            ApplyCamera();
            Log("Plan3D: scene put in the box " + std::to_string(u0) + "," + std::to_string(v0) + " - " + std::to_string(u1) + "," +
                std::to_string(v1));
        }
    }
    // the plan's box, set by the window when it draws the page (it may come after the open)
    if (g_optViewport) {
        const float x0 = static_cast<float>(Var(movie, "root1.insideX0", 0.0)), y0 = static_cast<float>(Var(movie, "root1.insideY0", 0.0));
        const float x1 = static_cast<float>(Var(movie, "root1.insideX1", 0.0)), y1 = static_cast<float>(Var(movie, "root1.insideY1", 0.0));
        if (x1 > x0 && y1 > y0 && (x0 != g_rect[0] || y0 != g_rect[1] || x1 != g_rect[2] || y1 != g_rect[3]) && g_renderer) {
            RE::NiRect<float> area{x0, x1, y0, y1};
            g_renderer->SetViewport(*movie, area);
            g_rect[0] = x0;
            g_rect[1] = y0;
            g_rect[2] = x1;
            g_rect[3] = y1;
            Log("Plan3D: view box " + std::to_string(static_cast<int>(x0)) + "," + std::to_string(static_cast<int>(y0)) + "-" +
                std::to_string(static_cast<int>(x1)) + "," + std::to_string(static_cast<int>(y1)));
        }
    }
    const double dYaw = Var(movie, "root1.insideDYaw", 0.0), dPitch = Var(movie, "root1.insideDPitch", 0.0);
    const double zoom = Var(movie, "root1.insideZoom", 1.0);
    const double panX = Var(movie, "root1.insidePanX", 0.0), panY = Var(movie, "root1.insidePanY", 0.0);
    if (dYaw != 0.0 || dPitch != 0.0 || zoom != 1.0 || panX != 0.0 || panY != 0.0) {
        movie->SetVariable("root1.insideDYaw", Scaleform::GFx::Value(0.0));
        movie->SetVariable("root1.insideDPitch", Scaleform::GFx::Value(0.0));
        movie->SetVariable("root1.insideZoom", Scaleform::GFx::Value(1.0));
        movie->SetVariable("root1.insidePanX", Scaleform::GFx::Value(0.0));
        movie->SetVariable("root1.insidePanY", Scaleform::GFx::Value(0.0));
        if (g_frameNo - g_cameraLogFrame >= 60) {  // at most about once a second
            g_cameraLogFrame = g_frameNo;
            char buf[160];
            std::snprintf(buf, sizeof(buf), "Plan3D: camera moved at frame %d (yaw %.0f pitch %.0f zoom %.2f)", g_frameNo, g_view.yaw,
                          g_view.pitch, g_view.zoom);
            Log(buf);
        }
        Camera(static_cast<float>(dYaw), static_cast<float>(dPitch), static_cast<float>(zoom > 0.0 ? zoom : 1.0),
               static_cast<float>(panX), static_cast<float>(panY));
    }
    Scaleform::GFx::Value marks;
    movie->CreateArray(&marks);
    for (const float f : Marks()) marks.PushBack(Scaleform::GFx::Value(static_cast<double>(f)));
    movie->Invoke("root1.InsideMarks", nullptr, &marks, 1);
    if (g_runaway.Runaway()) {  // not once a frame: the view goes rather than freeze the game
        Log("Plan3D: the view's frames ran without the game's (" + std::to_string(g_frameNo) + "): closed");
        Close();
        g_frames = false;
        return;
    }
    if (!NextFrameUI([]() { Frame(); })) g_frames = false;
}

}  // namespace

std::string OpenFromPage(int a_door) {
    auto* movie = MenuMovie();
    if (!movie) return "The command window is not open.";
    const float x0 = static_cast<float>(Var(movie, "root1.insideX0", 0.0)), y0 = static_cast<float>(Var(movie, "root1.insideY0", 0.0));
    const float x1 = static_cast<float>(Var(movie, "root1.insideX1", 0.0)), y1 = static_cast<float>(Var(movie, "root1.insideY1", 0.0));
    const std::string why = Open(movie, a_door, 0u, x0, y0, x1, y1);
    if (!why.empty()) {
        Log("Plan3D: not opened (" + (g_planSite.empty() ? std::string("no place") : g_planSite) + "): " + why);
        return why;
    }
    movie->SetVariable("root1.insideClose", Scaleform::GFx::Value(false));
    if (!g_frames.exchange(true)) {
        if (const auto* tasks = F4SE::GetTaskInterface())
            tasks->AddUITask([]() { Frame(); });
        else
            g_frames = false;
    }
    return "";
}

// ---------------------------------------------------------------- the page's functions
//
// f4se.plugins.DPLC.Interior3DOpen(door, x0, y0, x1, y1) -> "" or why not
//                   .Interior3DClose()
//                   .Interior3DCamera(dYaw, dPitch, zoom, panX, panY)
//                   .Interior3DFloors(step)
//                   .Interior3DMarks() -> [u, v, shown, kind, state, ...]
//                   .Interior3DCaption() -> the room's name and floors
// Called by the page on the main thread (the UI's own calls), so the 3D work is safe there.

namespace {

double Arg(const Scaleform::GFx::FunctionHandler::Params& a_p, std::uint32_t a_i, double a_def = 0.0) {
    if (a_i >= a_p.argCount) return a_def;
    const auto& v = a_p.args[a_i];
    return v.IsNumber() ? v.GetNumber() : a_def;
}

class PageFn : public Scaleform::GFx::FunctionHandler {
public:
    enum class Which { Open, Close, Camera, Floors, Marks, Caption };
    explicit PageFn(Which a_which) : which(a_which) {}
    void Call(const Params& a_p) override {
        switch (which) {
            case Which::Open: {
                const std::string why = Open(a_p.movie, static_cast<int>(Arg(a_p, 0, -1.0)), 0u, static_cast<float>(Arg(a_p, 1)),
                                             static_cast<float>(Arg(a_p, 2)), static_cast<float>(Arg(a_p, 3)), static_cast<float>(Arg(a_p, 4)));
                if (a_p.retVal) *a_p.retVal = Scaleform::GFx::Value(why.c_str());
                if (!why.empty()) Log("Plan3D: not opened (" + (g_planSite.empty() ? std::string("no place") : g_planSite) + "): " + why);
                break;
            }
            case Which::Close:
                Close();
                break;
            case Which::Camera:
                Camera(static_cast<float>(Arg(a_p, 0)), static_cast<float>(Arg(a_p, 1)), static_cast<float>(Arg(a_p, 2, 1.0)),
                       static_cast<float>(Arg(a_p, 3)), static_cast<float>(Arg(a_p, 4)));
                break;
            case Which::Floors:
                Floors(static_cast<int>(Arg(a_p, 0)));
                break;
            case Which::Marks:
                if (a_p.retVal && a_p.movie) {
                    a_p.movie->CreateArray(a_p.retVal);
                    for (const float f : Marks()) a_p.retVal->PushBack(Scaleform::GFx::Value(static_cast<double>(f)));
                }
                break;
            case Which::Caption: {
                static std::string caption;  // the string outlives the call
                caption = Caption();
                if (a_p.retVal) *a_p.retVal = Scaleform::GFx::Value(caption.c_str());
                break;
            }
        }
    }

private:
    Which which;
};

PageFn g_fnOpen(PageFn::Which::Open), g_fnClose(PageFn::Which::Close), g_fnCamera(PageFn::Which::Camera),
    g_fnFloors(PageFn::Which::Floors), g_fnMarks(PageFn::Which::Marks), g_fnCaption(PageFn::Which::Caption);

bool OnMovie(Scaleform::GFx::Movie* a_view, Scaleform::GFx::Value* a_obj) {
    if (!a_view || !a_obj) return false;
    const std::pair<const char*, PageFn*> fns[] = {{"Interior3DOpen", &g_fnOpen},     {"Interior3DClose", &g_fnClose},
                                                   {"Interior3DCamera", &g_fnCamera}, {"Interior3DFloors", &g_fnFloors},
                                                   {"Interior3DMarks", &g_fnMarks},   {"Interior3DCaption", &g_fnCaption}};
    for (const auto& [name, fn] : fns) {
        Scaleform::GFx::Value v;
        a_view->CreateFunction(&v, fn);
        a_obj->SetMember(name, v);
    }
    return true;
}

}  // namespace

void RegisterScaleform() {
    if (const auto* sf = F4SE::GetScaleformInterface()) {
        Log(std::string("Plan3D: page functions ") + (sf->Register("DPLC", OnMovie) ? "registered" : "NOT registered"));
    }
}

}  // namespace dplc::plugin::plan3d

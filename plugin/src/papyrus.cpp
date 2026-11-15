// Papyrus natives for DPLC:Plugin (papyrus/Source/User/DPLC/Plugin.psc).
// Every function takes the runtime mutex, does a small amount of work and returns.
// Nothing here loops over the whole network on Papyrus' behalf.

#include "papyrus.hpp"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <unordered_map>
#include <charconv>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "F4SE/F4SE.h"
#include "RE/Fallout.h"

#include "dplc/placement.hpp"
#include "dplc/report.hpp"
#include "runtime.hpp"

namespace dplc::plugin {

namespace {

using namespace std::literals;
constexpr auto kScript = "DPLC:Plugin"sv;

// "Fallout4.esm|0x0001F278" -> {"Fallout4.esm", 0x01F278}. False if malformed.
bool ParseFormString(const std::string& s, std::string& file, std::uint32_t& id) {
    const auto bar = s.find('|');
    if (bar == std::string::npos) return false;
    std::string_view hex(s.data() + bar + 1, s.size() - bar - 1);
    if (hex.starts_with("0x") || hex.starts_with("0X")) hex.remove_prefix(2);
    if (std::from_chars(hex.data(), hex.data() + hex.size(), id, 16).ec != std::errc{}) return false;
    file.assign(s.data(), bar);
    id &= 0x00FFFFFF;
    return true;
}

RE::TESForm* ResolveFormString(const std::string& s) {
    std::string file;
    std::uint32_t id = 0;
    if (!ParseFormString(s, file, id)) return nullptr;
    auto* handler = RE::TESDataHandler::GetSingleton();
    auto* form = handler ? handler->LookupForm(id, file) : nullptr;
    if (!form) Log("Form not found: " + s);
    return form;
}

CargoCategory CategoryOf(RE::TESForm* form) {
    if (form->Is(RE::ENUM_FORM_ID::kAMMO)) return CargoCategory::Ammo;
    if (form->Is(RE::ENUM_FORM_ID::kWEAP)) return CargoCategory::Weapons;
    if (form->Is(RE::ENUM_FORM_ID::kARMO)) return CargoCategory::Armor;
    if (form->Is(RE::ENUM_FORM_ID::kALCH)) return CargoCategory::Aid;
    return CargoCategory::Materials;
}

float WeightOf(RE::TESForm* form) {
    if (auto* w = form->As<RE::TESWeightForm>()) return w->weight;
    return 0.0f;
}

const SimEvent* EventAt(std::int32_t i) {
    auto& pending = Runtime::Get().Pending();
    if (i < 0 || static_cast<std::size_t>(i) >= pending.size()) return nullptr;
    return &pending[static_cast<std::size_t>(i)];
}

// ------------------------------------------------------------- lifecycle

bool Initialize(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() || rt.LoadData();
}

bool ReloadData(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.LoadData();
}

void Advance(std::monostate, float a_gameDaysPassed) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    rt.AdvanceToGameDays(a_gameDaysPassed);
}

// ------------------------------------------------------------- commands

// Returns caravan id (> 0) or a negative DispatchError code.
std::int32_t Dispatch(std::monostate, RE::BSFixedString a_label, RE::BSFixedString a_origin,
                      RE::BSFixedString a_destination, std::int32_t a_carrier,
                      std::int32_t a_carrierCount, float a_escortPower,
                      std::vector<RE::TESForm*> a_items, std::vector<std::int32_t> a_counts,
                      float a_escortTroops, float a_escortSynths, float a_morale) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -100;

    DispatchOrder order;
    order.escortTroops = a_escortTroops;
    order.escortSynths = a_escortSynths;
    order.morale = a_morale;
    order.label = a_label.c_str();
    order.originId = a_origin.c_str();
    order.destinationId = a_destination.c_str();
    order.carrier = a_carrier == 1 ? CarrierKind::Robot : CarrierKind::Brahmin;
    order.carrierCount = static_cast<std::uint32_t>(std::max(0, a_carrierCount));
    order.escortPower = a_escortPower;
    for (std::size_t i = 0; i < a_items.size() && i < a_counts.size(); ++i) {
        RE::TESForm* form = a_items[i];
        if (!form || a_counts[i] <= 0) continue;
        order.cargo.add({form->GetFormID(), CategoryOf(form), WeightOf(form),
                         static_cast<std::uint32_t>(a_counts[i])});
    }

    const auto result = rt.Sim().dispatch(order);
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    if (!result) return -static_cast<std::int32_t>(result.error);
    return static_cast<std::int32_t>(result.id);
}

// ------------------------------------------------------------- escorts
// Gear power of items: weapon damage + armor rating, per piece.
float GearPower(std::monostate, std::vector<RE::TESForm*> a_items, std::vector<std::int32_t> a_counts) {
    double power = 0.0;
    for (std::size_t i = 0; i < a_items.size() && i < a_counts.size(); ++i) {
        RE::TESForm* form = a_items[i];
        if (!form || a_counts[i] <= 0) continue;
        double each = 0.0;
        if (auto* weap = form->As<RE::TESObjectWEAP>()) each = weap->weaponData.attackDamage;
        else if (auto* armo = form->As<RE::TESObjectARMO>()) each = armo->armorData.rating;
        power += each * a_counts[i];
    }
    return static_cast<float>(power);
}

EscortSpec MakeEscort(float a_minutemen, float a_synths, float a_settlers, float a_settlerGear,
                      std::int32_t a_playerLevel, float a_progressBonus, float a_gear) {
    EscortSpec e;
    e.minutemen = a_minutemen;
    e.synths = a_synths;
    e.settlers = a_settlers;
    e.settlerGear = a_settlerGear;
    e.playerLevel = a_playerLevel;
    e.progressBonus = a_progressBonus;
    e.gear = a_gear;
    return e;
}

float EscortPower(std::monostate, float a_minutemen, float a_synths, float a_settlers, float a_settlerGear,
                  std::int32_t a_playerLevel, float a_progressBonus, float a_gear) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return static_cast<float>(escortPower(
        rt.BalanceData(), MakeEscort(a_minutemen, a_synths, a_settlers, a_settlerGear, a_playerLevel, a_progressBonus, a_gear)));
}

float EscortMorale(std::monostate, float a_minutemen, float a_synths, float a_settlers, float a_settlerGear,
                   float a_progressBonus, float a_gear) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return static_cast<float>(escortMorale(
        rt.BalanceData(), MakeEscort(a_minutemen, a_synths, a_settlers, a_settlerGear, 1, a_progressBonus, a_gear)));
}

void SetSynthProduction(std::monostate, bool a_on) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setSynthProduction(a_on);
}

// Quest factions: 0 absent, 1 friendly, 2 neutral, 3 hostile, 4 destroyed.
void SetFactionStanding(std::monostate, RE::BSFixedString a_faction, std::int32_t a_standing) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_standing < 0 || a_standing > static_cast<std::int32_t>(FactionStanding::Destroyed)) return;
    const auto standing = static_cast<FactionStanding>(a_standing);
    const FactionState* before = rt.Sim().faction(a_faction.c_str());
    if (!before || before->standing != standing)
        Log(std::string("Faction ") + a_faction.c_str() + " -> " + std::to_string(a_standing));
    rt.Sim().setFactionStanding(a_faction.c_str(), standing);
}

void SetArtillery(std::monostate, bool a_on) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setArtillery(a_on);
}

float Synths(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().synths()) : 0.0f;
}

float RecruitBonus(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().recruitBonus()) : 0.0f;
}

bool CancelConvoy(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const bool ok = rt.Sim().cancel(static_cast<CaravanId>(a_id));
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    return ok;
}

bool PlayerEngaged(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().playerEngaged(static_cast<CaravanId>(a_id));
}

bool ResolveByPlayer(std::monostate, std::int32_t a_id, bool a_won, float a_survival) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const bool ok = rt.Sim().resolveByPlayer(static_cast<CaravanId>(a_id), a_won, a_survival);
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    return ok;
}

// Called once per fresh SOS with the player's distance to it (< 0 if unknown) and the
// game's timescale. Returns the new hold in game hours, or -1.
float SetSOSDistance(std::monostate, std::int32_t a_id, float a_distance, float a_timescale) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1.0f;
    const auto hold = rt.Sim().setSOSDistance(static_cast<CaravanId>(a_id), a_distance, a_timescale);
    if (!hold) return -1.0f;
    // Keep the queued SOS text ("Can hold about ...") in step with the new hold.
    for (auto& e : rt.Pending())
        if (e.type == EventType::AmbushStarted && e.caravan == static_cast<CaravanId>(a_id))
            e.holdHours = *hold;
    return static_cast<float>(*hold);
}

std::int32_t AddCheckpoint(std::monostate, RE::BSFixedString a_node, float a_strength, float a_troops) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    auto id = rt.Sim().addCheckpoint(a_node.c_str(), a_strength, a_troops);
    return id ? static_cast<std::int32_t>(*id) : 0;
}

// Checkpoints the player picks from the holotape or C.H.A.S.E. builds by itself
//; the game layer pays the materials.
// Tiers by the site's danger (balance.json "checkpointTiers"); materials are
// Fallout4.esm form ids: the workbench component and the scrap the convoy carries.
std::int32_t SiteTier(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().siteTier(a_node.c_str()) : -1;
}

const CheckpointTier* TierAt(std::int32_t a_tier) {
    const auto& tiers = Runtime::Get().BalanceData().checkpointTiers;
    return a_tier >= 0 && static_cast<std::size_t>(a_tier) < tiers.size() ? &tiers[static_cast<std::size_t>(a_tier)]
                                                                           : nullptr;
}

RE::BSFixedString TierName(std::monostate, std::int32_t a_tier) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* t = TierAt(a_tier);
    return t ? t->name.c_str() : "";
}

std::int32_t TierTroops(std::monostate, std::int32_t a_tier) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* t = TierAt(a_tier);
    return t ? t->troops : 0;
}

// 0 components, 1 scrap items, 2 counts.
std::vector<std::int32_t> TierColumn(std::int32_t a_tier, int a_column) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<std::int32_t> out;
    if (const auto* t = TierAt(a_tier))
        for (const auto& m : t->materials)
            out.push_back(static_cast<std::int32_t>(a_column == 0 ? m.component : a_column == 1 ? m.scrap : m.count));
    return out;
}
std::vector<std::int32_t> TierComponents(std::monostate, std::int32_t a_tier) { return TierColumn(a_tier, 0); }
std::vector<std::int32_t> TierScraps(std::monostate, std::int32_t a_tier) { return TierColumn(a_tier, 1); }
std::vector<std::int32_t> TierCounts(std::monostate, std::int32_t a_tier) { return TierColumn(a_tier, 2); }

std::int32_t TierCount(std::monostate) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    return static_cast<std::int32_t>(Runtime::Get().BalanceData().checkpointTiers.size());
}

// ------------------------------------------------------------- roadside posts, sites (2026-11-12)

// A place for a post on the road at (x, y): an existing node near, else a new one on
// the nearest road. Its node id, "" if no road is near.
RE::BSFixedString RoadsideSite(std::monostate, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const std::string id = rt.Sim().roadsideSite({a_x, a_y});
    if (!id.empty() && rt.Graph().node(rt.Graph().find(id)).roadside) Log("Roadside site: " + id);
    return id.c_str();
}

std::vector<RE::BSFixedString> SitesNear(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().sitesNear({a_x, a_y}, a_radius)) out.emplace_back(id.c_str());
    return out;
}

// [x, y, z, role, stage, owner: 0 nobody, 1 us, 2 an enemy], empty if unknown.
std::vector<float> SiteInfo(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Site* s = rt.Loaded() ? rt.Sim().site(a_id.c_str()) : nullptr;
    if (!s) return {};
    const float owner = s->owner.empty() ? 0.0f : s->owner == "us" ? 1.0f : 2.0f;
    return {static_cast<float>(s->pos.x), static_cast<float>(s->pos.y), static_cast<float>(s->z),
            static_cast<float>(s->role), static_cast<float>(s->stage), owner};
}

RE::BSFixedString SiteName(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Site* s = rt.Loaded() ? rt.Sim().site(a_id.c_str()) : nullptr;
    return s ? s->name.c_str() : "";
}

RE::BSFixedString SiteOwner(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Site* s = rt.Loaded() ? rt.Sim().site(a_id.c_str()) : nullptr;
    return s ? s->owner.c_str() : "";
}

// The Location (Fallout4.esm LCTN id) of the site nearest (x, y) within a_radius that
// is not a settlement (a sector's name for the objective; seen 2026-11-12: Riptide and
// Kendall borrowed Hangman's Alley's). 0 if none.
std::int32_t SiteLocationNear(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto& g = rt.Graph();
    for (const auto& id : rt.Sim().sitesNear({a_x, a_y}, a_radius)) {
        const Site* s = rt.Sim().site(id);
        if (!s || s->location.empty()) continue;
        const NodeIndex n = g.nearestNode(s->pos, NodeKind::Settlement);
        if (n != kInvalidNode && distance(g.node(n).pos, s->pos) <= 2000.0) continue;  // a settlement's own marker
        const auto bar = s->location.find('|');
        if (bar == std::string::npos) continue;
        try {
            return static_cast<std::int32_t>(std::stoul(s->location.substr(bar + 1), nullptr, 16));
        } catch (...) {
            continue;
        }
    }
    return 0;
}

// Captives taken near (x, y) go to the held sector there: its index, -1 if none.
std::int32_t AddCaptives(std::monostate, float a_x, float a_y, float a_count) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    const int zone = rt.Sim().addCaptives({a_x, a_y}, a_count);
    Log("Captives: " + std::to_string(static_cast<int>(a_count)) + " to sector " + std::to_string(zone));
    return zone;
}

float CaptivesIn(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().captivesIn(a_zone)) : 0.0f;
}

// The hand-made layout for a site: [form, x, y, rot] repeated; empty = automatic.
std::vector<float> SitePieces(std::monostate, RE::BSFixedString a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<float> out;
    const Site* s = rt.Loaded() ? rt.Sim().site(a_id.c_str()) : nullptr;
    if (!s) return out;
    for (const auto& p : s->pieces) {
        out.push_back(static_cast<float>(p.form));
        out.push_back(p.x);
        out.push_back(p.y);
        out.push_back(p.rot);
    }
    return out;
}

float CheckpointBuildHours(std::monostate) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    return static_cast<float>(Runtime::Get().BalanceData().checkpointBuildHours);
}

// ------------------------------------------------------------- checkpoint 3D sets
// The checkpoint nearest to a point within radius, "" if none.
RE::BSFixedString NearestCheckpoint(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const Checkpoint* cp = rt.Sim().checkpointNear({a_x, a_y}, a_radius);
    return cp ? rt.Graph().node(cp->node).id.c_str() : "";
}

// Ours or an enemy faction's (CheckpointFaction tells which).
const Checkpoint* CheckpointAtNode(const RE::BSFixedString& a_node) {
    return Runtime::Get().Sim().postAt(a_node.c_str());
}

// 0 none, 1 being built, 2 manned, 3 mothballed.
std::int32_t CheckpointStage(std::monostate, RE::BSFixedString a_node) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const Checkpoint* cp = Runtime::Get().Loaded() ? CheckpointAtNode(a_node) : nullptr;
    return !cp ? 0 : cp->building ? 1 : cp->mothballed ? 3 : 2;
}

std::int32_t CheckpointTroopsAt(std::monostate, RE::BSFixedString a_node) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const Checkpoint* cp = Runtime::Get().Loaded() ? CheckpointAtNode(a_node) : nullptr;
    return cp ? static_cast<std::int32_t>(std::lround(cp->troops)) : 0;
}

std::int32_t CheckpointTierAt(std::monostate, RE::BSFixedString a_node) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const Checkpoint* cp = Runtime::Get().Loaded() ? CheckpointAtNode(a_node) : nullptr;
    return cp ? static_cast<std::int32_t>(Runtime::Get().BalanceData().tierOfStrength(cp->strength)) : -1;
}

float NodeHeading(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().siteHeading(rt.Graph().find(a_node.c_str()))) : 0.0f;
}

const std::vector<SetPiece>* PiecesOf(std::int32_t a_tier, bool a_building) {
    const auto* t = TierAt(a_tier);
    return t ? (a_building ? &t->building : &t->built) : nullptr;
}

std::vector<std::int32_t> SetPieceForms(std::monostate, std::int32_t a_tier, bool a_building) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<std::int32_t> out;
    if (const auto* pieces = PiecesOf(a_tier, a_building))
        for (const auto& p : *pieces) out.push_back(static_cast<std::int32_t>(p.form));
    return out;
}

// x, y, rot, z for each piece, flattened.
std::vector<float> SetPieceOffsets(std::monostate, std::int32_t a_tier, bool a_building) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<float> out;
    if (const auto* pieces = PiecesOf(a_tier, a_building))
        for (const auto& p : *pieces) {
            out.push_back(static_cast<float>(p.x));
            out.push_back(static_cast<float>(p.y));
            out.push_back(static_cast<float>(p.rot));
            out.push_back(static_cast<float>(p.z));
        }
    return out;
}

// [spawn range, despawn range]
std::vector<float> CheckpointSetRanges(std::monostate) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto& b = Runtime::Get().BalanceData();
    return {static_cast<float>(b.checkpointSpawnRange), static_cast<float>(b.checkpointDespawnRange)};
}

// The soldiers of a post: ours ("") or the faction's (balance.json checkpointFactions).
std::int32_t CheckpointSoldier(std::monostate, RE::BSFixedString a_faction) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto& b = Runtime::Get().BalanceData();
    const auto* set = a_faction.empty() ? nullptr : b.checkpointFaction(a_faction.c_str());
    return static_cast<std::int32_t>(set && set->soldier ? set->soldier : b.checkpointSoldier);
}

// A reference's footprint from its base object's bounds (OBND), scale and turn.
std::optional<Footprint> FootprintOf(RE::TESObjectREFR* a_ref) {
    auto* base = a_ref->GetObjectReference();
    if (!base) return std::nullopt;
    const auto& bd = base->boundData;
    const double scale = a_ref->refScale ? a_ref->refScale / 100.0 : 1.0;
    const double heading = a_ref->data.angle.z * 180.0 / 3.14159265358979323846;
    const double offX = (bd.boundMin.x + bd.boundMax.x) * 0.5 * scale;
    const double offY = (bd.boundMin.y + bd.boundMax.y) * 0.5 * scale;
    const Vec2 right = headingRight(heading), forward = headingForward(heading);
    Footprint f;
    f.center = {a_ref->data.location.x + right.x * offX + forward.x * offY,
                a_ref->data.location.y + right.y * offX + forward.y * offY};
    f.halfX = (bd.boundMax.x - bd.boundMin.x) * 0.5 * scale;
    f.halfY = (bd.boundMax.y - bd.boundMin.y) * 0.5 * scale;
    f.heading = heading;
    f.zMin = a_ref->data.location.z + bd.boundMin.z * scale;
    f.zMax = a_ref->data.location.z + bd.boundMax.z * scale;
    return f;
}

// Where the 3D set of a checkpoint goes, from the references loaded around it: the
// road piece nearest to the node gives the spot and the heading; everything else
// that stands there (buildings, trees, other mods' objects) is kept clear of.
// Flattened: [x, y, z, heading, mirrored, pieces, spots], then per layout piece
// [placed, x, y, heading, form, z] (the slot's variant for this site, in the
// look; z raises it), then per spot [x, y] (the guards, then the Brahmin).
// Main thread (bound non-threadsafe): it walks the loaded cells.
std::vector<float> PlanCheckpointSet(std::monostate, RE::BSFixedString a_node, std::int32_t a_tier, bool a_building) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    const auto* pieces = PiecesOf(a_tier, a_building);
    auto* tes = RE::TES::GetSingleton();
    if (n == kInvalidNode || !pieces || !tes) return {};
    const auto& node = rt.Graph().node(n);
    const auto& b = rt.BalanceData();
    const double hint = rt.Sim().siteHeading(n);

    // Every exterior cell within the scan must be loaded, or what stands there is
    // unknown: wait for a later check (Papyrus tries again on its next tick).
    if (!tes->interiorCell && tes->gridCells) {
        std::vector<std::pair<float, float>> loaded;
        const auto dim = tes->gridCells->dimension;
        for (std::uint32_t gx = 0; gx < dim; ++gx)
            for (std::uint32_t gy = 0; gy < dim; ++gy)
                if (auto* cell = tes->gridCells->GetCell(gx, gy); cell && cell->IsAttached())
                    if (auto* c = cell->GetCoordinates()) loaded.emplace_back(c->worldX, c->worldY);
        for (double dx : {-1500.0, 0.0, 1500.0})
            for (double dy : {-1500.0, 0.0, 1500.0}) {
                const double px = node.pos.x + dx, py = node.pos.y + dy;
                const bool in = std::ranges::any_of(loaded, [&](const auto& c) {
                    return px >= c.first && px < c.first + 4096.0 && py >= c.second && py < c.second + 4096.0;
                });
                if (!in) return {};
            }
    }

    // Vanilla statics are mostly precombined and never loaded as references: what
    // Fallout4.esm has here comes from site_refs.json; the loaded references add
    // what other mods put there.
    std::vector<RoadSegment> roads;
    std::vector<Footprint> obstacles;
    std::size_t fromEsm = 0;
    if (const auto* site = rt.SiteRefsOf(node.id)) {
        roads = site->roads;
        obstacles = site->obstacles;
        fromEsm = obstacles.size();
    }
    int scanned = 0;
    const RE::NiPoint3 origin{static_cast<float>(node.pos.x), static_cast<float>(node.pos.y), static_cast<float>(node.z)};
    tes->ForEachReferenceInRange(origin, 3000.0f, [&](RE::TESObjectREFR* a_ref) {
        ++scanned;
        // Fallout4.esm's own references are in site_refs.json already (with their names,
        // so trees count by the trunk); mods' and workshop-built ones are added here.
        if (!a_ref || a_ref->IsDisabled() || a_ref->IsDeleted() || a_ref->Is(RE::ENUM_FORM_ID::kACHR) ||
            (a_ref->GetFormID() >> 24) == 0)
            return RE::BSContainer::ForEachResult::kContinue;
        auto* base = a_ref->GetObjectReference();
        constexpr RE::ENUM_FORM_ID kSolid[] = {RE::ENUM_FORM_ID::kSTAT, RE::ENUM_FORM_ID::kSCOL, RE::ENUM_FORM_ID::kMSTT,
                                               RE::ENUM_FORM_ID::kFURN, RE::ENUM_FORM_ID::kCONT, RE::ENUM_FORM_ID::kTREE,
                                               RE::ENUM_FORM_ID::kDOOR, RE::ENUM_FORM_ID::kFLOR, RE::ENUM_FORM_ID::kTERM,
                                               RE::ENUM_FORM_ID::kACTI};
        if (!base || base->GetFormID() < 0x800 ||  // hard-coded markers
            std::ranges::none_of(kSolid, [&](RE::ENUM_FORM_ID t) { return base->Is(t); }))
            return RE::BSContainer::ForEachResult::kContinue;
        auto f = FootprintOf(a_ref);
        if (!f) return RE::BSContainer::ForEachResult::kContinue;
        if (rt.IsRoadPiece(base->GetFormID())) {
            // Road kit pieces run along their own x axis through their origin.
            const auto& bd = base->boundData;
            const double scale = a_ref->refScale ? a_ref->refScale / 100.0 : 1.0;
            const Vec2 o{a_ref->data.location.x, a_ref->data.location.y};
            const Vec2 r = headingRight(f->heading);
            roads.push_back({{o.x + r.x * bd.boundMin.x * scale, o.y + r.y * bd.boundMin.x * scale},
                             {o.x + r.x * bd.boundMax.x * scale, o.y + r.y * bd.boundMax.x * scale},
                             std::min({std::abs(static_cast<double>(bd.boundMin.y)), std::abs(static_cast<double>(bd.boundMax.y)), 600.0}) * scale,
                             f->zMin, f->zMax});
        } else if (std::max(f->halfX, f->halfY) >= 20.0 && f->zMax - f->zMin >= 40.0) {
            if (base->Is(RE::ENUM_FORM_ID::kTREE)) f->halfX = f->halfY = std::min({f->halfX, f->halfY, 48.0});  // the trunk
            obstacles.push_back(*f);  // flat things (decals, curbs) and small clutter are walked over
        }
        return RE::BSContainer::ForEachResult::kContinue;
    });

    RoadSpot spot = roadSpotNear(node.pos, node.z, roads, hint, 1500.0);
    const bool onRoad = spot.found;
    if (!onRoad) spot = {true, node.pos, hint, b.checkpointLayoutHalfWidth};
    // Whatever covers the spot itself is ground the road runs on (a bridge deck, a lot).
    std::erase_if(obstacles, [&](const Footprint& f) { return contains(f, spot.pos) || contains(f, node.pos); });

    std::vector<SetPiece> layout = *pieces;  // each slot's variant for this site
    for (std::size_t i = 0; i < layout.size(); ++i) layout[i].form = layout[i].formAt(node.id, i);
    // An enemy post: the faction's own look (its barriers, no Minutemen flag).
    const Checkpoint* owner = rt.Sim().postAt(node.id);
    if (const auto* set = owner && !owner->faction.empty() ? b.checkpointFaction(owner->faction) : nullptr)
        for (auto& p : layout)
            for (const auto& [from, to] : set->swaps)
                if (p.form == from) p.form = to;
    std::erase_if(layout, [](const SetPiece& p) { return p.form == 0; });
    std::vector<PieceShape> shapes;
    for (const auto& p : layout) {
        PieceShape s;
        auto* form = RE::TESForm::GetFormByID(p.form);
        if (auto* obj = form ? form->As<RE::TESBoundObject>() : nullptr) {
            const auto& bd = obj->boundData;
            s.halfX = std::max(8.0, (bd.boundMax.x - bd.boundMin.x) * 0.5);
            s.halfY = std::max(8.0, (bd.boundMax.y - bd.boundMin.y) * 0.5);
            s.offX = (bd.boundMin.x + bd.boundMax.x) * 0.5;
            s.offY = (bd.boundMin.y + bd.boundMax.y) * 0.5;
            s.height = std::max(16.0, static_cast<double>(bd.boundMax.z - bd.boundMin.z));
        }
        shapes.push_back(s);
    }
    std::vector<Vec2> spots = b.checkpointGuardSpots;
    spots.push_back(b.checkpointBrahminSpot);
    const SetPlan plan = planCheckpointSet(spot, node.z, layout, shapes, obstacles, spots, b.checkpointLayoutHalfWidth);

    std::vector<float> out{static_cast<float>(spot.pos.x), static_cast<float>(spot.pos.y), static_cast<float>(node.z),
                           static_cast<float>(spot.heading), plan.mirrored ? 1.0f : 0.0f,
                           static_cast<float>(plan.pieces.size()), static_cast<float>(plan.guards.size())};
    int left = 0;
    for (std::size_t i = 0; i < plan.pieces.size(); ++i) {
        const auto& p = plan.pieces[i];
        out.insert(out.end(), {p.placed ? 1.0f : 0.0f, static_cast<float>(p.pos.x), static_cast<float>(p.pos.y),
                               static_cast<float>(p.heading), static_cast<float>(layout[i].form),  // Fallout4.esm ids fit a float
                               static_cast<float>(layout[i].z)});
        left += p.placed ? 0 : 1;
    }
    for (const auto& g : plan.guards) out.insert(out.end(), {static_cast<float>(g.x), static_cast<float>(g.y)});
    Log("Set plan " + std::string(a_node.c_str()) + ": " + std::to_string(scanned) + " refs loaded, " +
        std::to_string(roads.size()) + " road lines, " + std::to_string(fromEsm) + " + " +
        std::to_string(obstacles.size() - std::min(obstacles.size(), fromEsm)) + " obstacles (esm + loaded); " +
        (onRoad ? "road at " + std::to_string(static_cast<int>(spot.pos.x)) + ", " +
                      std::to_string(static_cast<int>(spot.pos.y)) + " heading " +
                      std::to_string(static_cast<int>(spot.heading)) + " half width " +
                      std::to_string(static_cast<int>(spot.halfWidth))
                : std::string("NO road piece within 1500, node used")) +
        "; " + (plan.mirrored ? "left" : "right") + " side, " + std::to_string(left) + " pieces left out");
    return out;
}

// 0 if a construction convoy from origin to site would go, else the DispatchError
// (2 same place, 5 taken or occupied, 4 no road); checked before paying.
std::int32_t BuildRefusal(std::monostate, RE::BSFixedString a_origin, RE::BSFixedString a_site) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 100;
    return static_cast<std::int32_t>(rt.Sim().buildRefusal(a_origin.c_str(), a_site.c_str()));
}

// The construction convoy from the paying settlement; returns the convoy id, or
// -(DispatchError) if refused (5 the site is taken).
std::int32_t DispatchBuild(std::monostate, RE::BSFixedString a_origin, RE::BSFixedString a_site, float a_escortPower,
                           float a_morale, std::vector<RE::TESForm*> a_items, std::vector<std::int32_t> a_counts,
                           bool a_automatic, std::int32_t a_tier) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -100;
    DispatchOrder order;
    order.label = a_automatic ? "Checkpoint (C.H.A.S.E.)" : "Checkpoint";
    order.originId = a_origin.c_str();
    order.carrier = CarrierKind::Brahmin;
    order.carrierCount = 1;
    order.escortPower = a_escortPower;
    order.morale = a_morale;
    for (std::size_t i = 0; i < a_items.size() && i < a_counts.size(); ++i) {
        RE::TESForm* form = a_items[i];
        if (!form || a_counts[i] <= 0) continue;
        order.cargo.add({form->GetFormID(), CategoryOf(form), WeightOf(form), static_cast<std::uint32_t>(a_counts[i])});
    }
    const auto result = rt.Sim().dispatchBuild(order, a_site.c_str(), a_automatic, a_tier);  // a_tier < 0: recommended
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    // Seen 2026-11-12: a post ordered at a bridge never came; now the log says why.
    Log("Build convoy " + std::string(a_origin.c_str()) + " -> " + a_site.c_str() + ", tier " + std::to_string(a_tier) +
        (result ? ": convoy #" + std::to_string(result.id) + ", " + std::to_string(static_cast<int>(result.plannedHours)) + " h"
                : ": refused (" + std::to_string(static_cast<int>(result.error)) + ")"));
    if (!result) return -static_cast<std::int32_t>(result.error);
    return static_cast<std::int32_t>(result.id);
}

std::vector<RE::BSFixedString> CheckpointSites(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().checkpointSites()) out.emplace_back(id.c_str());
    return out;
}

std::int32_t SiteDanger(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().siteDanger(a_node.c_str()) : -1;
}

std::vector<RE::BSFixedString> CheckpointSuppliers(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().checkpointSuppliers(a_node.c_str())) out.emplace_back(id.c_str());
    return out;
}

void SetAutoCheckpoints(std::monostate, bool a_on) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setAutoCheckpoints(a_on);
}

bool AutoCheckpoints(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().autoCheckpoints();
}

std::int32_t AutoCheckpointCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().autoCheckpointCount() : 0;
}

std::vector<RE::BSFixedString> NextAutoCheckpoints(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().nextAutoCheckpoints()) out.emplace_back(id.c_str());
    return out;
}

// ------------------------------------------------------------- battles (round 5)
// Plans: 0 Frontal, 1 Flank, 2 Encircle, 3 Ambush, 4 Hit and run, 5 Feigned retreat,
// 6 Night raid, 7 Barrage, 8 Siege. Operations return the battle id, 0 if refused.

BattlePlan PlanOf(std::int32_t a_plan) {
    return a_plan >= 0 && static_cast<std::size_t>(a_plan) < kBattlePlanCount ? static_cast<BattlePlan>(a_plan)
                                                                               : BattlePlan::Frontal;
}

void FlushEvents(Runtime& rt) {
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
}

std::int32_t OrderAssault(std::monostate, std::int32_t a_zone, float a_minutemen, float a_synths, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto id = rt.Sim().orderAssault(a_zone, a_minutemen, a_synths, PlanOf(a_plan));
    FlushEvents(rt);
    return id ? static_cast<std::int32_t>(*id) : 0;
}

std::int32_t OrderRaid(std::monostate, std::int32_t a_zone, float a_minutemen, float a_synths, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto id = rt.Sim().orderRaid(a_zone, a_minutemen, a_synths, PlanOf(a_plan));
    FlushEvents(rt);
    return id ? static_cast<std::int32_t>(*id) : 0;
}

std::int32_t SpoilingAttack(std::monostate, std::int32_t a_zone, float a_minutemen, float a_synths) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto id = rt.Sim().spoilingAttack(a_zone, a_minutemen, a_synths);
    FlushEvents(rt);
    return id ? static_cast<std::int32_t>(*id) : 0;
}

bool SetDefensePlan(std::monostate, std::int32_t a_zone, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().setDefensePlan(a_zone, PlanOf(a_plan));
}

bool OrderPlan(std::monostate, std::int32_t a_battle, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().orderPlan(static_cast<std::uint32_t>(a_battle), PlanOf(a_plan));
}

bool OrderRetreat(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().orderRetreat(static_cast<std::uint32_t>(a_battle));
}

bool SetPlayerPresent(std::monostate, std::int32_t a_battle, bool a_present) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().setPlayerPresent(static_cast<std::uint32_t>(a_battle), a_present);
}

// 0 none, 1 Preston Garvey, 2 Ronnie Shaw.
void SetFieldCommander(std::monostate, std::int32_t a_commander) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded() && a_commander >= 0 && a_commander <= 2)
        rt.Sim().setFieldCommander(static_cast<FieldCommander>(a_commander));
}

bool CommanderWounded(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().commanderWounded();
}

void SetOwnedSettlements(std::monostate, std::vector<RE::BSFixedString> a_nodes) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    std::vector<std::string> ids;
    for (const auto& n : a_nodes) ids.emplace_back(n.c_str());
    rt.Sim().setOwnedSettlements(ids);
}

RE::BSFixedString PlanName(std::monostate, std::int32_t a_plan) {
    return planName(PlanOf(a_plan));
}

// A report for a message box: logged first (if the game dies showing it, DPLC.log
// says which and how long), and cut to a size a message box surely takes.
RE::BSFixedString Shown(const char* a_name, std::string a_text) {
    constexpr std::size_t kMax = 1200;
    Log(std::string("Report shown: ") + a_name + ", " + std::to_string(a_text.size()) + " chars");
    if (a_text.size() > kMax) a_text = a_text.substr(0, kMax) + "\n...";
    return RE::BSFixedString(a_text.c_str());
}

RE::BSFixedString BattleReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? Shown("battles", battleReport(rt.Sim())) : "Uplink dead. Blame the Pentagon.";
}

// The sector whose centre is nearest (enemy-held only if asked), or -1.
std::int32_t NearestZone(std::monostate, float a_x, float a_y, bool a_enemyOnly) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::int32_t best = -1;
    double bestDist = 0.0;
    const auto& zones = rt.Sim().threat().zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        if (a_enemyOnly && (zones[i].playerHeld || zones[i].activity <= 0.0)) continue;
        const double d = distance(zones[i].center, {a_x, a_y});
        if (best < 0 || d < bestDist) {
            best = static_cast<std::int32_t>(i);
            bestDist = d;
        }
    }
    return best;
}

// Console tests only (DPLC:Debug.Troops): soldiers into the pools without waiting.
void AddTroops(std::monostate, float a_minutemen, float a_synths) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    rt.Sim().returnTroops(a_minutemen);
    rt.Sim().returnSynths(a_synths);
}

// The newest battle still being fought, for "orders to the current battle".
std::int32_t LatestBattle(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::int32_t id = 0;
    for (const auto& b : rt.Sim().battles())
        if (b.outcome == BattleOutcome::Ongoing) id = std::max(id, static_cast<std::int32_t>(b.id));
    return id;
}

// ---- holotape orders (0 assault, 1 raid, 2 liberation, 3 enemy post, 4 diversion)
LogisticsSim::OrderKind OrderKindOf(std::int32_t a_kind) {
    using K = LogisticsSim::OrderKind;
    switch (a_kind) {
        case 1: return K::Raid;
        case 2: return K::Liberation;
        case 3: return K::Post;
        case 4: return K::Diversion;
        default: return K::Assault;
    }
}

// Any kind of order: the battle id, 0 if refused.
std::int32_t SendOrder(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, float a_minutemen, float a_synths,
                       std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto id = rt.Sim().sendOrder(OrderKindOf(a_kind), a_target.c_str(), a_minutemen, a_synths, PlanOf(a_plan));
    return id ? static_cast<std::int32_t>(*id) : 0;
}

// The order as an army on the march: its convoy id (> 0); -(battle id) when there was
// no settlement to march from and the battle started at once; 0 refused.
constexpr std::int32_t kOccupiedAtOnce = -999999;  // StartMarch: taken without a march or a battle

std::int32_t StartMarch(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, float a_minutemen, float a_synths,
                        std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    std::uint32_t battle = 0;
    const auto id = rt.Sim().startMarch(OrderKindOf(a_kind), a_target.c_str(), a_minutemen, a_synths, PlanOf(a_plan), &battle);
    if (!id) {
        Log(std::string("March refused: ") + a_target.c_str());
        return 0;
    }
    if (const Caravan* c = *id > 0 ? rt.Sim().caravan(*id) : nullptr)
        Log("Army #" + std::to_string(*id) + " marching from " + rt.Graph().node(c->origin).id + " to " +
            rt.Graph().node(c->destination).id + " (" + a_target.c_str() + "), " +
            std::to_string(static_cast<int>(c->escortTroops)) + " men");
    else if (battle == 0) {  // no man's land, nowhere to march from: held at once
        Log(std::string("No man's land occupied at once: ") + a_target.c_str());
        return kOccupiedAtOnce;
    } else
        Log("No settlement to march from: battle #" + std::to_string(battle) + " at once");
    return *id > 0 ? static_cast<std::int32_t>(*id) : -static_cast<std::int32_t>(battle);
}

// Hours an army on the march still needs, -1 if none.
float MarchHoursLeft(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    if (!c) return -1.0f;
    double left = 0.0;
    for (std::size_t i = c->stepIndex; i < c->route.steps.size(); ++i) {
        const auto& e = rt.Graph().edge(c->route.steps[i].edge);
        left += (e.length - (i == c->stepIndex ? c->progress : 0.0)) / rt.Sim().balance().speed(e.road);
    }
    return static_cast<float>(left);
}

// Armies on the march, oldest first.
std::vector<std::int32_t> MarchIds(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (const auto& c : rt.Sim().caravans())
        if (c.march) out.push_back(static_cast<std::int32_t>(c.id));
    return out;
}

// [x, y, z] of a convoy or army on its road now (z from the nodes it walks between),
// then [x, y] of where it is heading next; empty if gone.
std::vector<float> ConvoyPosition(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    const auto at = rt.Loaded() ? rt.Sim().caravanPosition(static_cast<CaravanId>(a_convoy)) : std::nullopt;
    if (!c || !at) return {};
    NodeIndex from = c->origin, to = c->destination;
    double t = 0.0;
    if (c->stepIndex < c->route.steps.size()) {
        const auto& s = c->route.steps[c->stepIndex];
        from = s.from;
        to = s.to;
        const double len = rt.Graph().edge(s.edge).length;
        t = len > 0.0 ? std::clamp(c->progress / len, 0.0, 1.0) : 0.0;
    }
    const auto& a = rt.Graph().node(from);
    const auto& b = rt.Graph().node(to);
    return {static_cast<float>(at->x), static_cast<float>(at->y), static_cast<float>(a.z + (b.z - a.z) * t),
            static_cast<float>(b.pos.x), static_cast<float>(b.pos.y)};
}

// Where a convoy or army is going (node id), "" if gone.
RE::BSFixedString ConvoyDestination(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    return c && c->destination < rt.Graph().nodeCount() ? rt.Graph().node(c->destination).id.c_str() : "";
}

// An army's order: its target (sector or node id, as the holotape sent it), "" if none.
RE::BSFixedString MarchTarget(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    return c && c->march ? c->marchTarget.c_str() : "";
}

// An army's order kind (OrderKind: 0 assault, 1 raid, 2 liberation, 3 post, 4 feint), -1 if none.
std::int32_t MarchKind(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    return c && c->march ? c->marchKind : -1;
}

// "Army #n to <target>: <men> men, about <h> h" for the Battles page.
RE::BSFixedString MarchLine(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    if (!c || !c->march) return "";
    double left = 0.0;
    for (std::size_t i = c->stepIndex; i < c->route.steps.size(); ++i) {
        const auto& e = rt.Graph().edge(c->route.steps[i].edge);
        left += (e.length - (i == c->stepIndex ? c->progress : 0.0)) / rt.Sim().balance().speed(e.road);
    }
    char hours[16];
    std::snprintf(hours, sizeof hours, "%.0f", std::ceil(left));
    const std::string state = c->state == CaravanState::EnRoute ? "marching" : "UNDER ATTACK";
    // The order's target (a sector's name), not the crossroads the army walks to.
    std::string where = rt.Graph().node(c->destination).name;
    const int zone = rt.Sim().findZone(c->marchTarget);
    if (zone >= 0) where = rt.Sim().zoneName(zone);
    return ("Army #" + std::to_string(c->id) + " to " + where + ": " +
            std::to_string(static_cast<int>(std::lround(c->escortTroops + c->escortSynths))) + " men, " + state +
            ", about " + hours + " h")
        .c_str();
}

bool EventMarch(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e && e->march;
}

// Soldiers with a convoy (an army on the march: its men), 0 if none.
float ConvoyTroops(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    return c ? static_cast<float>(c->escortTroops + c->escortSynths) : 0.0f;
}

// A battle in 3D: [x, y, kind, ours, enemy, morale], empty if it is over.
std::vector<float> BattleState(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    if (!b || b->outcome != BattleOutcome::Ongoing) return {};
    return {static_cast<float>(b->pos.x), static_cast<float>(b->pos.y), static_cast<float>(static_cast<int>(b->kind)),
            static_cast<float>(b->ours()), static_cast<float>(b->enemy), static_cast<float>(b->hasPeople() ? b->morale : 100.0),
            rt.Sim().waitingForDark(*b) ? 1.0f : 0.0f};  // [6]: a night raid lying low until dark
}

// For the 3D battle: [plan, planFactor, backfire 0/1,
// artillery power, enemy familiarity 0..1]. Empty if the battle is gone.
std::vector<float> BattlePlanInfo(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    if (!b) return {};
    const double familiarity = b->backfire ? 1.0 : std::clamp(2.0 * (1.0 - b->planFactor), 0.0, 1.0);
    return {static_cast<float>(static_cast<int>(b->plan)), static_cast<float>(b->planFactor),
            b->backfire ? 1.0f : 0.0f, static_cast<float>(b->artillery), static_cast<float>(familiarity)};
}

// The last round's note for the Battles page, "" if none yet.
RE::BSFixedString BattleNote(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    return b ? b->note.c_str() : "";
}

RE::BSFixedString BattleFactionOf(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    return b ? b->faction.c_str() : "";
}

bool TakeBattle3D(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().takeBattle3D(static_cast<std::uint32_t>(a_battle));
    if (ok) Log("Battle #" + std::to_string(a_battle) + " fought in 3D");
    return ok;
}

// The dead already counted during each 3D fight (Battle3DLosses), for the result line:
// the result itself only carries what was not counted yet.
std::unordered_map<std::int32_t, std::pair<double, double>> g_lost3D;
std::string OneDecimal(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f", v);
    return buf;
}

bool ResolveBattle3D(std::monostate, std::int32_t a_battle, float a_oursLost, float a_enemyLost, std::int32_t a_result) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().resolveBattle3D(static_cast<std::uint32_t>(a_battle), a_oursLost, a_enemyLost, a_result);
    const auto before = g_lost3D[a_battle];
    g_lost3D.erase(a_battle);
    Log("Battle #" + std::to_string(a_battle) + " 3D result " + std::to_string(a_result) + ": the whole fight cost us " +
        OneDecimal(before.first + a_oursLost) + ", them " + OneDecimal(before.second + a_enemyLost) + " (at the end " +
        OneDecimal(a_oursLost) + " / " + OneDecimal(a_enemyLost) + ")");
    return ok;
}

// The dead of a 3D fight so far (since the last call): the Battles page shows them.
bool Battle3DLosses(std::monostate, std::int32_t a_battle, float a_oursLost, float a_enemyLost) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().battle3DLosses(static_cast<std::uint32_t>(a_battle), a_oursLost, a_enemyLost);
    if (ok) {
        auto& sum = g_lost3D[a_battle];
        sum.first += a_oursLost;
        sum.second += a_enemyLost;
    }
    return ok;
}

// A night raid lying low: the player opened fire there, they go in now (frontal).
bool GoInNow(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().goInNow(static_cast<std::uint32_t>(a_battle));
    if (ok) Log("Battle #" + std::to_string(a_battle) + ": the player went in, the night raid follows now");
    return ok;
}

// Our men killed after a fight (lingering, the held camp) at (x, y).
std::int32_t MenKilled(std::monostate, float a_x, float a_y, float a_men) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    const int zone = rt.Sim().menKilled({a_x, a_y}, a_men);
    Log("Men killed after the fight: " + std::to_string(static_cast<int>(a_men)) +
        (zone >= 0 ? " from the garrison of " + rt.Sim().threat().zones()[static_cast<std::size_t>(zone)].id : " from the pool"));
    return zone;
}

// ---- enemy checkpoints
// "" ours, else the faction holding the post at the node ("" too if none).
RE::BSFixedString CheckpointFaction(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Checkpoint* cp = rt.Loaded() ? rt.Sim().postAt(a_node.c_str()) : nullptr;
    return cp ? cp->faction.c_str() : "";
}

bool PostClearedByPlayer(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().postClearedByPlayer(a_node.c_str());
}

bool ScuttleCheckpoint(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().scuttleCheckpoint(a_node.c_str());
}

bool AddEnemyPost(std::monostate, RE::BSFixedString a_node, RE::BSFixedString a_faction, std::int32_t a_tier) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().addEnemyPost(a_node.c_str(), a_faction.c_str(), a_tier).has_value();
}

// 3D morale: men of a faction broke and got away near (x, y); they regroup in its
// nearest sector. The sector index, -1 if none (creatures never count).
std::int32_t EnemyFled(std::monostate, RE::BSFixedString a_faction, float a_x, float a_y, std::int32_t a_men) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().enemyFled(a_faction.c_str(), {a_x, a_y}, a_men) : -1;
}

// [x, y] of the faction's nearest sector it still holds, empty if none (where its
// fighters come from in 3D).
std::vector<float> FactionHome(std::monostate, RE::BSFixedString a_faction, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const InfluenceZone* best = nullptr;
    if (rt.Loaded())
        for (const auto& z : rt.Sim().threat().zones())
            if (!z.playerHeld && !z.skipped && sameId(z.faction, a_faction.c_str()) &&
                (!best || distance(z.center, {a_x, a_y}) < distance(best->center, {a_x, a_y})))
                best = &z;
    return best ? std::vector<float>{static_cast<float>(best->center.x), static_cast<float>(best->center.y)}
                : std::vector<float>{};
}

// A convoy's escort morale (0..100), -1 if unknown.
float ConvoyMorale(std::monostate, std::int32_t a_convoy) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Caravan* c = rt.Loaded() ? rt.Sim().caravan(static_cast<CaravanId>(a_convoy)) : nullptr;
    return c ? static_cast<float>(c->morale) : -1.0f;
}

// 0 absent, 1 friendly, 2 neutral, 3 hostile, 4 destroyed (as SetFactionStanding).
std::int32_t FactionStandingOf(std::monostate, RE::BSFixedString a_faction) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const FactionState* f = rt.Loaded() ? rt.Sim().faction(a_faction.c_str()) : nullptr;
    return f ? static_cast<std::int32_t>(f->standing) : 0;
}

bool WarTight(std::monostate, RE::BSFixedString a_faction) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().warTight(a_faction.c_str());
}

// Our checkpoints' node ids, nearest to (x, y) first (the holotape's "blow it up").
std::vector<RE::BSFixedString> OwnCheckpoints(std::monostate, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::pair<double, std::string>> found;
    if (rt.Loaded())
        for (const auto& cp : rt.Sim().threat().checkpoints())
            if (cp.node < rt.Graph().nodeCount())
                found.emplace_back(distance(rt.Graph().node(cp.node).pos, {a_x, a_y}), rt.Graph().node(cp.node).id);
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<RE::BSFixedString> out;
    for (const auto& f : found) out.emplace_back(f.second.c_str());
    return out;
}

// Battles under way and where, for the distant-battle effects: [x, y, kind, faction
// index] each (faction index: 0 ours only, 1 gunners, 2 other).
std::vector<float> BattleSpots(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<float> out;
    if (!rt.Loaded()) return out;
    for (const auto& b : rt.Sim().battles()) {
        if (b.outcome != BattleOutcome::Ongoing || rt.Sim().waitingForDark(b)) continue;  // no gunfire while they lie low
        out.insert(out.end(), {static_cast<float>(b.pos.x), static_cast<float>(b.pos.y),
                               static_cast<float>(static_cast<int>(b.kind)), sameId(b.faction, "gunners") ? 1.0f : 2.0f});
    }
    return out;
}

// Sector ids (assault, raid) or occupied settlement node ids (liberation), nearest first.
std::vector<RE::BSFixedString> OrderTargets(std::monostate, std::int32_t a_kind, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().orderTargets(OrderKindOf(a_kind), {a_x, a_y})) out.emplace_back(id.c_str());
    return out;
}

// 0..1, -1 if the order would be refused.
float ForecastOrder(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, float a_minutemen, float a_synths,
                    std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1.0f;
    return static_cast<float>(
        rt.Sim().forecastOrder(OrderKindOf(a_kind), a_target.c_str(), a_minutemen, a_synths, PlanOf(a_plan)));
}

// ---- guns and plans, told to the player
void SetArtilleryShells(std::monostate, std::int32_t a_shells) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setArtilleryShells(a_shells);
}

RE::BSFixedString ArtilleryNodeId(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().balance().artilleryNode.c_str() : "";
}

// The guns' state, for an order's target ("" target: in general). "" before Old Guns.
RE::BSFixedString GunsLine(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const std::string target = a_target.c_str();
    std::optional<Vec2> pos;
    if (!target.empty()) {
        if (a_kind == 2 || a_kind == 3) {  // a settlement or an enemy post: a node
            const NodeIndex n = rt.Graph().find(target);
            if (n != kInvalidNode) pos = rt.Graph().node(n).pos;
        } else {
            for (const auto& z : rt.Sim().threat().zones())
                if (sameId(z.id, target)) pos = z.center;
        }
    }
    return gunsLine(rt.Sim(), pos ? &*pos : nullptr).c_str();
}

std::vector<std::int32_t> OrderPlans(std::monostate, std::int32_t a_kind) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (auto p : rt.Sim().orderPlans(OrderKindOf(a_kind))) out.push_back(static_cast<std::int32_t>(p));
    return out;
}

RE::BSFixedString OrderProblem(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, float a_minutemen,
                               float a_synths, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    return rt.Sim().orderProblem(OrderKindOf(a_kind), a_target.c_str(), a_minutemen, a_synths, PlanOf(a_plan)).c_str();
}

RE::BSFixedString PlanBlurb(std::monostate, std::int32_t a_plan) {
    return planBlurb(PlanOf(a_plan));
}

std::int32_t EffectiveOrderPlan(std::monostate, std::int32_t a_kind, RE::BSFixedString a_target, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return a_plan;
    return static_cast<std::int32_t>(rt.Sim().effectiveOrderPlan(OrderKindOf(a_kind), a_target.c_str(), PlanOf(a_plan)));
}

std::vector<std::int32_t> BattleIds(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (auto id : rt.Sim().battleIds()) out.push_back(static_cast<std::int32_t>(id));
    return out;
}

std::int32_t BattleZone(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    return b ? b->zone : -1;
}

RE::BSFixedString BattlePlace(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().battlePlace(static_cast<std::uint32_t>(a_battle)).c_str() : "";
}

// One line on a battle: plan, enemy, round, ours and morale (the enemy's numbers stay
// in the field reports, which carry the fog of war).
RE::BSFixedString BattleLine(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    if (!b) return "";
    char buf[200];
    std::snprintf(buf, sizeof(buf), "#%u %s against %s, hour %d. Ours %.0f, morale %.0f.", b->id,
                  planName(b->plan), b->faction.c_str(), b->round, b->ours(), b->hasPeople() ? b->morale : 100.0);
    return buf;
}

// Where a sector or a battle is ([x, y, z]; z 0), for the holotape's own marker when
// there is no reference to point at. Empty if unknown.
std::vector<float> ZonePosition(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& zones = rt.Sim().threat().zones();
    if (!rt.Loaded() || a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size()) return {};
    const auto& c = zones[static_cast<std::size_t>(a_zone)].center;
    return {static_cast<float>(c.x), static_cast<float>(c.y), 0.0f};
}

std::vector<float> BattlePosition(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const Battle* b = rt.Loaded() ? rt.Sim().battle(static_cast<std::uint32_t>(a_battle)) : nullptr;
    if (!b) return {};
    return {static_cast<float>(b->pos.x), static_cast<float>(b->pos.y), 0.0f};
}

// The map marker of a Location (its worldLocMarker), for quest markers on lairs.
RE::TESObjectREFR* LocationMarker(std::monostate, RE::BGSLocation* a_loc) {
    if (!a_loc) return nullptr;
    const auto ptr = a_loc->worldLocMarker.get();
    return ptr.get();
}

bool RemoveCheckpoint(std::monostate, std::int32_t a_id) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().removeCheckpoint(static_cast<CheckpointId>(a_id));
}

bool SetZoneModifier(std::monostate, RE::BSFixedString a_zone, float a_modifier) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().setZoneModifier(a_zone.c_str(), a_modifier);
}

// ------------------------------------------------------------- war layer
// Zones are addressed by index (events carry it).

// The player cleared a lair: its sector is taken (ZoneTaken event). False if it was
// already the player's or the lair feeds no sector.
bool LairCleared(std::monostate, RE::BSFixedString a_lair, bool a_decisive) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().lairCleared(a_lair.c_str(), a_decisive)) return false;
    Log(std::string("Lair cleared: ") + a_lair.c_str());
    return true;
}

bool LairRespawned(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().lairRespawned(a_lair.c_str());
}

// The player walked into a held lair the game respawned: 1 = the garrison sweeps it,
// 2 = retaken by attack (no garrison), 0 = nothing (LogisticsSim::lairFoundRespawned).
std::int32_t LairFoundRespawned(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const int r = rt.Sim().lairFoundRespawned(a_lair.c_str());
    if (r == 1) Log(std::string("Held lair respawned, the garrison sweeps it: ") + a_lair.c_str());
    return r;
}

// No man's land (LogisticsSim::lairEmptied, vacantRetaken).
bool LairEmptied(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().lairEmptied(a_lair.c_str())) return false;
    Log(std::string("Lair cleared by the player, no man's land: ") + a_lair.c_str());
    return true;
}

bool VacantRetaken(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().vacantRetaken(a_lair.c_str())) return false;
    Log(std::string("No man's land respawned, the old owner is back: ") + a_lair.c_str());
    return true;
}

// Sectors without a lair node (LogisticsSim::zoneEmptied, zoneRetaken, zoneClearMethod).
bool ZoneEmptied(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().zoneEmptied(a_zone)) return false;
    Log("Sector cleared by the player, no man's land: " + rt.Sim().zoneName(a_zone));
    return true;
}

bool ZoneRetaken(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().zoneRetaken(a_zone)) return false;
    Log("No man's land respawned, the old owner is back: " + rt.Sim().zoneName(a_zone));
    return true;
}

std::int32_t ZoneClearMethod(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().zoneClearMethod(a_zone) : 0;
}

bool ZoneVacant(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& zones = rt.Sim().threat().zones();
    return rt.Loaded() && a_zone >= 0 && static_cast<std::size_t>(a_zone) < zones.size() &&
           zones[static_cast<std::size_t>(a_zone)].vacant;
}

// An enemy sector the player could clear by area: its index, -1 if none near (x, y).
std::int32_t AreaZoneNear(std::monostate, float a_x, float a_y) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    const auto& zones = rt.Sim().threat().zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (z.playerHeld || z.vacant || z.skipped || z.activity <= 0.0) continue;
        if (rt.Sim().zoneClearMethod(static_cast<int>(i)) != 2) continue;
        const double reach = std::min(z.radius * 0.5, 3000.0);
        if (distance(z.center, Vec2{a_x, a_y}) <= reach) return static_cast<std::int32_t>(i);
    }
    return -1;
}

std::vector<std::int32_t> VacantZones(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    for (const int z : rt.Sim().vacantZones()) out.push_back(z);
    return out;
}

std::vector<RE::BSFixedString> VacantLairs(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().vacantLairs()) out.emplace_back(id.c_str());
    return out;
}

// The game layer's answer to Faction.IsPlayerEnemy for a simulation faction.
void SetFactionPeaceful(std::monostate, RE::BSFixedString a_faction, bool a_peaceful) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    static std::unordered_map<std::string, bool> last;  // log changes only
    const std::string f = a_faction.c_str();
    const auto it = last.find(f);
    if (it == last.end() || it->second != a_peaceful) {
        Log("Faction " + f + (a_peaceful ? ": not hostile to the player, its sectors left out" : ": hostile to the player"));
        last[f] = a_peaceful;
    }
    rt.Sim().setFactionPeaceful(f, a_peaceful);
}

bool LairHeld(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const int z = rt.Sim().zoneOfLair(rt.Graph().find(a_lair.c_str()));
    return z >= 0 && rt.Sim().threat().zones()[static_cast<std::size_t>(z)].playerHeld;
}

// A sector we hold shows its garrison in 3D. The nearest
// held, garrisoned sector whose lair (else centre) is within a_range, -1 if none.
std::int32_t HeldZoneNear(std::monostate, float a_x, float a_y, float a_range) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return -1;
    const auto& zones = rt.Sim().threat().zones();
    std::int32_t best = -1;
    double bestDist = 0.0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const auto& z = zones[i];
        if (!z.playerHeld || z.skipped || z.garrison < 1.0 || z.underAttack) continue;
        Vec2 at = z.center;
        for (NodeIndex n = 0; n < rt.Graph().nodeCount(); ++n)
            if (rt.Sim().zoneOfLair(n) == static_cast<int>(i)) at = rt.Graph().node(n).pos;
        const double d = distance(at, {a_x, a_y});
        if (d <= a_range && (best < 0 || d < bestDist)) {
            best = static_cast<std::int32_t>(i);
            bestDist = d;
        }
    }
    return best;
}

// ---- war layer 2
RE::BSFixedString DailyReportText(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? dailyReport(rt.Sim()).c_str() : "";
}

RE::BSFixedString RosterReportText(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rosterReport(rt.Sim()).c_str() : "";
}

// [army, reserve, reserve limit, kits, supplies, armed share]
std::vector<float> ArmyNumbers(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& s = rt.Sim();
    return {static_cast<float>(s.armySize()), static_cast<float>(s.manpower()), static_cast<float>(s.manpowerLimit()),
            static_cast<float>(s.weapons()), static_cast<float>(s.supplies()), static_cast<float>(s.armedShare())};
}

// [weapons, supplies, recruits, zone] of the last taken sector.
std::vector<float> LastSalvage(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& v = rt.Sim().lastSalvage();
    return {static_cast<float>(v.weapons), static_cast<float>(v.supplies), static_cast<float>(v.recruits),
            static_cast<float>(v.zone)};
}

// Spies: mission 0 recon, 1 sabotage, 2 agitation, 3 disinformation, 4 assassination,
// 5 counter-intelligence; a_target = sector id (an occupied settlement node id for
// agitation, "" for counter-intelligence). The agent id, 0 if refused.
std::int32_t SendSpy(std::monostate, std::int32_t a_mission, RE::BSFixedString a_target) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_mission < 0 || a_mission >= static_cast<int>(SpyMission::Count)) return 0;
    const auto m = static_cast<SpyMission>(a_mission);
    const std::string target = a_target.c_str();
    const int zone = m == SpyMission::Agitate || m == SpyMission::CounterIntel ? -1 : rt.Sim().findZone(target);
    const auto id = rt.Sim().sendSpy(m, zone, m == SpyMission::Agitate ? target : std::string());
    if (id) Log("Spy sent: " + std::string(spyMissionName(m)) + " at '" + target + "', agent " + std::to_string(id));
    return static_cast<std::int32_t>(id);
}

// The chance the best free agent would have (0..1), -1 if none is free.
float SpyChanceNow(std::monostate, std::int32_t a_mission) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_mission < 0 || a_mission >= static_cast<int>(SpyMission::Count)) return -1.0f;
    const Soldier* best = nullptr;
    for (const auto& s : rt.Sim().roster())
        if (s.status == 0 && s.posting == 0 && (!best || s.role > best->role || (s.role == best->role && s.rank > best->rank)))
            best = &s;
    return best ? static_cast<float>(rt.Sim().spyChance(static_cast<SpyMission>(a_mission), best->id)) : -1.0f;
}

RE::BSFixedString SpyMissionName(std::monostate, std::int32_t a_mission) {
    return a_mission >= 0 && a_mission < static_cast<int>(SpyMission::Count) ? spyMissionName(static_cast<SpyMission>(a_mission))
                                                                             : "";
}

// Sectors (ids) with one of our agents working there now (for the disguised agent in 3D).
std::vector<RE::BSFixedString> SpyZonesNow(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& zones = rt.Sim().threat().zones();
    for (const auto& j : rt.Sim().spyJobs())
        if (j.zone >= 0 && static_cast<std::size_t>(j.zone) < zones.size()) out.emplace_back(zones[j.zone].id.c_str());
    return out;
}

// 0 off, 1 attack, 2 hold, 3 fall back.
void SetFrontStance(std::monostate, std::int32_t a_stance) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setFrontStance(static_cast<FrontStance>(std::clamp(a_stance, 0, 3)));
}

std::int32_t FrontStanceNow(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<std::int32_t>(rt.Sim().frontStance()) : 0;
}

void SetAutoGarrison(std::monostate, bool a_on) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setAutoGarrison(a_on);
}

bool AutoGarrisonOn(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().autoGarrison();
}

// ------------------------------------------------------------- relief, feints, quartermaster (2026-11-11)

void SetQuartermaster(std::monostate, bool a_on) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setQuartermaster(a_on);
}

bool QuartermasterOn(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().quartermaster();
}

// Settlement node ids whose supply run to the arsenal is due now (usually none).
std::vector<RE::BSFixedString> NextSupplyRuns(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& id : rt.Sim().nextSupplyRuns()) out.emplace_back(id.c_str());
    return out;
}

// [escort soldiers per run, share of each stack kept, hours to the next run, arsenal supplies]
std::vector<float> SupplyRunInfo(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& b = rt.BalanceData();
    const auto& sim = rt.Sim();
    return {static_cast<float>(b.supplyRunEscort), static_cast<float>(b.supplyRunKeep),
            static_cast<float>(std::max(0.0, sim.nextSupplyRunAt() - sim.now())), static_cast<float>(sim.supplies())};
}

RE::BSFixedString ArsenalNode(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? RE::BSFixedString(rt.BalanceData().artilleryNode.c_str()) : RE::BSFixedString("");
}

// Enemy men on their way to relieve a battle (not yet arrived).
float ReliefOnWay(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().reliefOnWay(static_cast<std::uint32_t>(a_battle))) : 0.0f;
}

// "Sgt. Walter Brennan" lines of the named soldiers in a battle.
std::vector<RE::BSFixedString> SoldiersInBattle(std::monostate, std::int32_t a_battle) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto id : rt.Sim().soldiersIn(static_cast<std::uint32_t>(a_battle)))
        if (const Soldier* s = rt.Sim().soldier(id)) out.emplace_back((std::string(rankName(s->rank)) + " " + s->name).c_str());
    return out;
}

// Rear camps behind a big front. Node ids of crossroads
// in sectors we hold that are on the frontline (our rear camps), then "|", then
// crossroads in organized enemy sectors next to our ground (their camps).
std::vector<RE::BSFixedString> RearCampSites(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    const auto& sim = rt.Sim();
    const auto& zones = sim.threat().zones();
    auto campIn = [&](bool ours) {
        for (std::size_t i = 0; i < zones.size(); ++i) {
            const auto& z = zones[i];
            if (z.skipped) continue;
            if (ours && !(z.playerHeld && sim.isFrontline(static_cast<int>(i)))) continue;
            if (!ours && (z.playerHeld || z.activity <= 0.0 || sim.balance().doctrine(z.faction).retreatShare <= 0.0)) continue;
            NodeIndex best = kInvalidNode;
            double bestDist = 0.0;
            for (NodeIndex n = 0; n < rt.Graph().nodeCount(); ++n) {
                const auto& node = rt.Graph().node(n);
                if (node.kind != NodeKind::Junction) continue;
                const double d = distance(node.pos, z.center);
                if (d <= z.radius && (best == kInvalidNode || d < bestDist)) {
                    best = n;
                    bestDist = d;
                }
            }
            if (best != kInvalidNode) out.emplace_back(rt.Graph().node(best).id.c_str());
        }
    };
    campIn(true);
    out.emplace_back("|");
    campIn(false);
    return out;
}

// Fighters per side in a 3D battle (balance.json battle3DMax).
std::int32_t Battle3DMax(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().balance().battle3DMax : 12;
}

// The player's HUD colour (Fallout4Prefs.ini [Interface] iHUDColorR/G/B) as 0xRRGGBB,
// for the command window; the default Pip-Boy green if unreadable.
std::int32_t HudColor(std::monostate) {
    auto read = [](const char* a_name, std::int32_t a_default) {
        const RE::Setting* s = RE::GetINISetting(a_name);
        if (!s) return a_default;
        if (s->GetType() == RE::Setting::SETTING_TYPE::kInt) return std::clamp(s->GetInt(), 0, 255);
        if (s->GetType() == RE::Setting::SETTING_TYPE::kUInt) return static_cast<std::int32_t>(std::min<std::uint32_t>(s->GetUInt(), 255));
        return a_default;
    };
    return (read("iHUDColorR:Interface", 26) << 16) | (read("iHUDColorG:Interface", 255) << 8) | read("iHUDColorB:Interface", 128);
}

// ---- war map (the command window's Map page)
// Each layer as items: the line the window draws ("|"-separated), the card shown
// when it is picked ("Label: value" lines) and what the window can order on it
// ("action|target"). Papyrus cannot split strings, so all of it is made here.
//   0 sectors     id|name|x|y|radius|faction|flags|garrison|strength
//                 flags: 1 ours, 2 no man's land, 4 under attack, 8 frontline,
//                 16 raided (weakened), 32 sweep pending, 64 a battle there
//   1 settlements id|name|x|y|flags|garrison|attacker   flags: 1 ours, 2 occupied, 4 under attack
//   2 battles     id|x|y|kind|ours|enemy|faction|place|waiting for dark (0/1)
//   3 on the road id|x|y|toX|toY|men|type   type: 0 convoy, 1 army, 2 construction
//   4 posts       node|name|x|y|faction ("" ours)|troops|flags   flags: 1 manned, 2 building, 4 idle
// Actions: assault|<sector id>, hold|<sector id>, liberate|<node>, post|<node>,
// battle|<battle id>.
struct MapItem {
    std::string line, info, action;
};

std::string Num(double v) { return std::to_string(static_cast<long long>(std::lround(v))); }
std::string Dec(double v) {
    char b[24];
    std::snprintf(b, sizeof b, "%.1f", v);
    return b;
}
std::string Title(std::string s) {  // "gunners" -> "Gunners"
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}
const char* BattleKindName(BattleKind k) {
    switch (k) {
        case BattleKind::ZoneDefense: return "Sector defence";
        case BattleKind::Assault: return "Assault";
        case BattleKind::Raid: return "Raid";
        case BattleKind::CheckpointDefense: return "Post defence";
        case BattleKind::Spoiling: return "Spoiling attack";
        case BattleKind::SettlementDefense: return "Settlement defence";
        case BattleKind::Liberation: return "Liberation";
        case BattleKind::Uprising: return "Uprising";
        case BattleKind::PostAssault: return "Attack on a post";
        case BattleKind::Diversion: return "Feint";
    }
    return "Battle";
}

// Under the simulation lock.
std::vector<MapItem> MapItems(Runtime& rt, int a_kind) {
    std::vector<MapItem> out;
    const auto& sim = rt.Sim();
    const auto& g = rt.Graph();
    if (a_kind == 0) {
        const auto& zones = sim.threat().zones();
        for (std::size_t i = 0; i < zones.size() && out.size() < 120; ++i) {
            const auto& z = zones[i];
            if (z.skipped || (z.activity <= 0.0 && !z.playerHeld && !z.vacant)) continue;
            const int zi = static_cast<int>(i);
            bool fighting = false;
            for (const auto& b : sim.battles()) fighting |= b.zone == zi && b.outcome == BattleOutcome::Ongoing;
            const bool front = sim.isFrontline(zi);
            const double cut = sim.encircledDays(zi);
            const int flags = (z.playerHeld ? 1 : 0) | (z.vacant ? 2 : 0) | (z.underAttack ? 4 : 0) | (front ? 8 : 0) |
                              (z.suppression > 0.0 ? 16 : 0) | (z.sweepPending ? 32 : 0) | (fighting ? 64 : 0) | (cut > 0.0 ? 128 : 0);
            const double strength = z.strength * z.modifier * z.activity * (1.0 - z.suppression);
            const std::string name = sim.zoneName(zi);
            MapItem it;
            it.line = z.id + "|" + name + "|" + Num(z.center.x) + "|" + Num(z.center.y) + "|" + Num(z.radius) + "|" + z.faction + "|" +
                      std::to_string(flags) + "|" + Dec(z.garrison) + "|" + Dec(strength);
            it.info = name + "\n";
            if (z.playerHeld) {
                it.info += "Held by: Minutemen\nGarrison: " + Num(z.garrison) + " men\nWants it back: " + Title(z.faction) + "\n";
            } else if (z.vacant) {
                it.info += "Held by: nobody\nWas: " + Title(z.faction) + "\nOur men can walk in without a fight.\n";
                it.action = "hold|" + z.id;
            } else {
                it.info += "Held by: " + Title(z.faction) + "\nStrength: " + Dec(strength) + " of 5\n";
                it.action = "assault|" + z.id;
            }
            if (front) it.info += "Front: yes\n";
            if (cut > 0.0) {
                it.info += std::string(z.playerHeld ? "Cut off: no road home is ours" : "Cut off: no help can reach them") + " (day " +
                           std::to_string(static_cast<int>(cut) + 1) + ")\n";
                if (z.playerHeld && !z.underAttack && !fighting) it.action = "breakout|" + z.id;  // the General's call
            }
            if (sim.prisonersAt(zi) >= 1.0) it.info += "Our men held here: " + Num(sim.prisonersAt(zi)) + " (take it to free them)\n";
            if (z.underAttack) it.info += "Under attack!\n";
            if (fighting && !z.underAttack) it.info += "Battle: under way\n";
            if (z.suppression > 0.0) it.info += "Raided: weakened for now\n";
            if (z.sweepPending) it.info += "Sweep: when you go there\n";
            out.push_back(std::move(it));
        }
    } else if (a_kind == 1) {
        const auto& owned = sim.ownedSettlements();
        for (NodeIndex n = 0; n < g.nodeCount() && out.size() < 120; ++n) {
            const auto& node = g.node(n);
            if (node.kind != NodeKind::Settlement) continue;
            const bool ours = std::find(owned.begin(), owned.end(), n) != owned.end();
            const SettlementState* s = sim.settlement(node.id);
            const bool occupied = s && s->occupied, attacked = s && s->underAttack;
            const int flags = (ours ? 1 : 0) | (occupied ? 2 : 0) | (attacked ? 4 : 0);
            MapItem it;
            it.line = node.id + "|" + node.name + "|" + Num(node.pos.x) + "|" + Num(node.pos.y) + "|" + std::to_string(flags) + "|" +
                      Dec(s ? s->garrison : 0.0) + "|" + (s ? s->attacker : std::string());
            it.info = node.name + "\nSettlement: " + std::string(ours ? "ours" : "not ours") + "\n";
            if (occupied) {
                it.info += "Occupied by: " + Title(s->attacker) + "\nOccupiers: about " + Num(s->occupiers) + "\n";
                it.action = "liberate|" + node.id;
            }
            if (attacked) it.info += "Under attack by: " + Title(s->attacker) + "\n";
            if (s && s->garrison >= 1.0) it.info += "Garrison: " + Num(s->garrison) + " men\n";
            if (s && ours) it.info += "Defense: " + Num(s->defenseRating) + "\nSettlers: " + Num(s->settlers) + "\n";
            out.push_back(std::move(it));
        }
    } else if (a_kind == 2) {
        for (const auto& b : sim.battles()) {
            if (b.outcome != BattleOutcome::Ongoing || out.size() >= 60) continue;
            const std::string place = sim.battlePlace(b.id);
            const NodeIndex pn = place.empty() ? kInvalidNode : g.find(place);
            const std::string name = pn != kInvalidNode ? g.node(pn).name : (b.zone >= 0 ? sim.zoneName(b.zone) : std::string("the field"));
            const bool dark = sim.waitingForDark(b);
            MapItem it;
            it.line = std::to_string(b.id) + "|" + Num(b.pos.x) + "|" + Num(b.pos.y) + "|" + std::to_string(static_cast<int>(b.kind)) + "|" +
                      Dec(b.ours()) + "|" + Dec(b.enemy) + "|" + b.faction + "|" + name + "|" + (dark ? "1" : "0");
            it.info = "Battle at " + name + "\nKind: " + BattleKindName(b.kind) + "\nAgainst: " + Title(b.faction) + "\nPlan: " +
                      planName(b.plan) + "\nOurs: " + Num(b.ours()) + " men\nMorale: " + Num(b.hasPeople() ? b.morale : 100.0) +
                      "\nHour: " + std::to_string(b.round) + "\n";
            if (dark) it.info += "Waiting for dark.\n";
            if (b.in3D) it.info += "You are there.\n";
            if (!b.note.empty()) it.info += b.note + "\n";
            it.action = "battle|" + std::to_string(b.id);
            out.push_back(std::move(it));
        }
    } else if (a_kind == 3) {
        for (const auto& c : sim.caravans()) {
            if (out.size() >= 60) break;
            const auto at = sim.caravanPosition(c.id);
            if (!at || c.destination >= g.nodeCount()) continue;
            const auto& dest = g.node(c.destination);
            const int type = c.march ? 1 : c.build ? 2 : 0;
            MapItem it;
            it.line = std::to_string(c.id) + "|" + Num(at->x) + "|" + Num(at->y) + "|" + Num(dest.pos.x) + "|" + Num(dest.pos.y) + "|" +
                      Dec(c.escortTroops) + "|" + std::to_string(type);
            double left = 0.0;
            for (std::size_t i = c.stepIndex; i < c.route.steps.size(); ++i) {
                const auto& e = g.edge(c.route.steps[i].edge);
                left += (e.length - (i == c.stepIndex ? c.progress : 0.0)) / sim.balance().speed(e.road);
            }
            const std::string kind = type == 1 ? "Army #" : type == 2 ? "Construction convoy #" : "Convoy #";
            it.info = kind + std::to_string(c.id) + "\nTo: " + dest.name + "\nFrom: " + g.node(c.origin).name + "\nMen: " + Num(c.escortTroops) +
                      "\nArrives in: about " + Num(std::ceil(left)) + " h\n" +
                      (c.state == CaravanState::EnRoute ? "" : "UNDER ATTACK!\n");
            out.push_back(std::move(it));
        }
    } else if (a_kind == 4) {
        auto post = [&](const Checkpoint& cp) {
            if (cp.node >= g.nodeCount() || out.size() >= 100) return;
            const auto& node = g.node(cp.node);
            const int flags = (cp.manned() ? 1 : 0) | (cp.building ? 2 : 0) | (cp.mothballed ? 4 : 0);
            MapItem it;
            it.line = node.id + "|" + node.name + "|" + Num(node.pos.x) + "|" + Num(node.pos.y) + "|" + cp.faction + "|" + Dec(cp.troops) +
                      "|" + std::to_string(flags);
            it.info = node.name + "\nPost: " + (cp.faction.empty() ? std::string("ours") : Title(cp.faction)) + "\nMen: " + Num(cp.troops) +
                      "\nState: " + (cp.building ? "being built" : cp.mothballed ? "idle (roads quiet)" : "manned") + "\n";
            if (!cp.faction.empty()) it.action = "post|" + node.id;
            out.push_back(std::move(it));
        };
        for (const auto& cp : sim.threat().checkpoints()) post(cp);
        for (const auto& cp : sim.threat().enemyPosts()) post(cp);
    }
    return out;
}

std::vector<RE::BSFixedString> MapData(std::monostate, std::int32_t a_kind) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& it : MapItems(rt, a_kind)) out.emplace_back(it.line.c_str());
    return out;
}

// The card of item a_index in layer a_kind (as MapData lists them), "" if gone.
RE::BSFixedString MapInfo(std::monostate, std::int32_t a_kind, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto items = MapItems(rt, a_kind);
    return a_index >= 0 && static_cast<std::size_t>(a_index) < items.size() ? items[static_cast<std::size_t>(a_index)].info.c_str() : "";
}

// What can be ordered on it: [action, target] ("" if nothing).
std::vector<RE::BSFixedString> MapAction(std::monostate, std::int32_t a_kind, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {"", ""};
    const auto items = MapItems(rt, a_kind);
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= items.size()) return {"", ""};
    const std::string& a = items[static_cast<std::size_t>(a_index)].action;
    const auto bar = a.find('|');
    if (bar == std::string::npos) return {"", ""};
    return {a.substr(0, bar).c_str(), a.substr(bar + 1).c_str()};
}

// How the war map names a side: creatures (ghouls, mirelurks, deathclaws: no mind to
// hold land) are all "wild" ground there; the simulation keeps them apart.
std::string MapSide(const LogisticsSim& sim, const std::string& faction) {
    const Doctrine& d = sim.balance().doctrine(faction);
    return d.infestation > 0.0 || d.roaming > 0.0 ? std::string("wild") : faction;
}

// Who holds the ground, for the war map's coloured provinces:
//   [0] "side|minX|minY|maxX|maxY" (world units; row 0 is the southern edge)
//   [1] faction names "minutemen,raiders,..." (index 0 is always us)
//   [2 + row] one token per cell, west to east, space separated: "faction.item.site"
//       (faction index in [1], item = the sector's index in MapData(0), site = the
//       place whose ground it is, as MapSites lists them, -1 none), "-" nobody and no
//       place ("-1.-1.site" nobody's, a place's ground; "-1.-1.site.f" nobody's under
//       the influence of faction f, drawn pale)
std::vector<RE::BSFixedString> MapProvinces(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    rt.Sim().ensureProvinces();
    const std::vector<std::int16_t> infl = rt.Sim().influence();
    const auto& sim = rt.Sim();
    const auto& roads = sim.ourRoadCells();
    const auto& cells = sim.provinces();
    const int side = sim.provinceSide();
    if (side <= 0 || cells.size() != static_cast<std::size_t>(side * side)) return out;
    // the sector's place in MapData(0), as MapItems lists them
    const auto& zones = sim.threat().zones();
    std::vector<int> item(zones.size(), -1);
    int listed = 0;
    for (std::size_t i = 0; i < zones.size() && listed < 120; ++i) {
        const auto& z = zones[i];
        if (z.skipped || (z.activity <= 0.0 && !z.playerHeld && !z.vacant)) continue;
        item[i] = listed++;
    }
    std::vector<std::string> factions{"minutemen"};
    auto factionIndex = [&](const std::string& name) {
        const std::string f = MapSide(sim, name);
        for (std::size_t k = 0; k < factions.size(); ++k)
            if (factions[k] == f) return static_cast<int>(k);
        factions.push_back(f);
        return static_cast<int>(factions.size() - 1);
    };
    // the site's place in MapSites (the skipped ones are left out there)
    const auto& sites = sim.sites();
    std::vector<int> siteItem(sites.size(), -1);
    int listedSites = 0;
    for (std::size_t s = 0; s < sites.size(); ++s)
        if (!sites[s].skipped) siteItem[s] = listedSites++;
    const auto& cellSites = sim.provinceSites();
    std::vector<std::string> rows;
    rows.reserve(static_cast<std::size_t>(side));
    for (int y = 0; y < side; ++y) {
        std::string row;
        for (int x = 0; x < side; ++x) {
            const auto cell = static_cast<std::size_t>(y * side + x);
            int owner = cells[cell];
            // our quiet road over a place's own people (they stay home), a rabble's sector
            // (raiders hold no roads) or nobody's ground; an army's ground stays theirs
            const bool rabble = owner > 0 && owner < LogisticsSim::kNativeBase && static_cast<std::size_t>(owner - 1) < zones.size() &&
                                sim.balance().doctrine(zones[static_cast<std::size_t>(owner - 1)].faction).encircles <= 0.0;
            if (cell < roads.size() && roads[cell] && (owner < 0 || owner >= LogisticsSim::kNativeBase || rabble)) owner = -1;
            if (x > 0) row += ' ';
            int site = -1;
            if (cell < cellSites.size() && cellSites[cell] >= 0 && static_cast<std::size_t>(cellSites[cell]) < siteItem.size())
                site = siteItem[static_cast<std::size_t>(cellSites[cell])];
            if (owner < 0) {  // nobody's: no man's land (grey) round a cleared place, and whose influence it is under
                if (!sim.noMansLand(static_cast<int>(cell))) site = -1;  // unclaimed land: bare, or pale under influence
                const int in = cell < infl.size() ? infl[cell] : -1;
                const std::string who = in > 0 ? sim.provinceOwnerName(in) : std::string();
                const int inf = in == 0 ? 0 : who.empty() ? -1 : factionIndex(who);
                if (site < 0 && inf < 0)
                    row += "-";
                else
                    row += "-1.-1." + std::to_string(site) + (inf >= 0 ? "." + std::to_string(inf) : std::string());
                continue;
            }
            int f = 0, it = -1;
            if (owner >= LogisticsSim::kNativeBase) {
                f = factionIndex(sim.provinceOwnerName(owner));  // a place held by its own people
            } else if (owner > 0 && static_cast<std::size_t>(owner - 1) < zones.size()) {
                const auto zi = static_cast<std::size_t>(owner - 1);
                f = factionIndex(zones[zi].faction);
                it = item[zi];
            }
            row += std::to_string(f) + "." + std::to_string(it) + "." + std::to_string(site);
        }
        rows.push_back(std::move(row));
    }
    const Vec2 lo = sim.provinceMin(), hi = sim.provinceMax();
    out.emplace_back((std::to_string(side) + "|" + Num(lo.x) + "|" + Num(lo.y) + "|" + Num(hi.x) + "|" + Num(hi.y)).c_str());
    std::string names;
    for (std::size_t k = 0; k < factions.size(); ++k) names += (k ? "," : "") + factions[k];
    out.emplace_back(names.c_str());
    for (const auto& r : rows) out.emplace_back(r.c_str());
    return out;
}

// The places on the war map (the game's map markers), each "name|x|y|kind|holder|role|stage"
// (kind = the marker type, its Pip-Boy icon; holder = "minutemen", an enemy faction or ""
// for nobody, from the provinces), kSitesPerLine of them per string joined by ';'.
// Seen in game 2026-11-14: one string each (310) came to Papyrus as None, past the 128
// elements a Papyrus array may hold.
constexpr std::size_t kSitesPerLine = 25;

// Which places the Pip-Boy shows (their map marker visible and enabled), by site index;
// set by Papyrus (SetSitesSeen) as it looks them over after a load. Not saved: -1 not
// looked at yet (shown), 0 hidden, 1 shown.
std::vector<std::int8_t> g_siteSeen;
constexpr std::int32_t kSiteBatch = 100;  // a Papyrus array holds at most 128

std::int32_t SiteCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<std::int32_t>(rt.Sim().sites().size()) : 0;
}

// The map marker form IDs (in Fallout4.esm) of sites a_start.. (kSiteBatch at most);
// 0 for a site with none there (it is not looked at: shown).
std::vector<std::int32_t> SiteMarkerIds(std::monostate, std::int32_t a_start) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded() || a_start < 0) return out;
    const auto& sites = rt.Sim().sites();
    for (std::size_t i = static_cast<std::size_t>(a_start); i < sites.size() && out.size() < kSiteBatch; ++i) {
        std::int32_t id = 0;
        const std::string& m = sites[i].marker;
        const auto bar = m.find('|');
        if (bar != std::string::npos && _stricmp(m.substr(0, bar).c_str(), "Fallout4.esm") == 0)
            id = static_cast<std::int32_t>(std::strtoul(m.c_str() + bar + 1, nullptr, 16));
        out.push_back(id);
    }
    return out;
}

// The Location form IDs (in Fallout4.esm) of sites a_start.. (kSiteBatch at most), 0 none.
std::vector<std::int32_t> SiteLocationIds(std::monostate, std::int32_t a_start) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded() || a_start < 0) return out;
    const auto& sites = rt.Sim().sites();
    for (std::size_t i = static_cast<std::size_t>(a_start); i < sites.size() && out.size() < kSiteBatch; ++i) {
        std::int32_t id = 0;
        const std::string& m = sites[i].location;
        const auto bar = m.find('|');
        if (bar != std::string::npos && _stricmp(m.substr(0, bar).c_str(), "Fallout4.esm") == 0)
            id = static_cast<std::int32_t>(std::strtoul(m.c_str() + bar + 1, nullptr, 16));
        out.push_back(id);
    }
    return out;
}

// Which sites the game has cleared (their Location), from Papyrus after a load; a change
// draws the war map's ground afresh.
void SetSitesCleared(std::monostate, std::int32_t a_start, std::vector<std::int32_t> a_cleared) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_start < 0) return;
    auto& sites = rt.Sim().sites();
    bool changed = false;
    for (std::size_t k = 0; k < a_cleared.size() && static_cast<std::size_t>(a_start) + k < sites.size(); ++k) {
        const bool c = a_cleared[k] != 0;
        auto& s = sites[static_cast<std::size_t>(a_start) + k];
        changed |= s.clearedInGame != c;
        s.clearedInGame = c;
    }
    if (changed) {
        rt.Sim().markProvincesStale();
        rt.Sim().syncClearedSectors();  // their sectors empty at once, not after a game hour
        for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    }
}

// Camps another mod gives the Minutemen (footholds.json): Papyrus asks the game whether
// each one's enable marker is on and sends it back; a change draws the ground afresh.
std::int32_t FootholdCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<std::int32_t>(rt.Sim().footholds().size()) : 0;
}

std::vector<std::int32_t> FootholdEnableIds(std::monostate, std::int32_t a_start) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded() || a_start < 0) return out;
    const auto& camps = rt.Sim().footholds();
    for (std::size_t i = static_cast<std::size_t>(a_start); i < camps.size() && out.size() < kSiteBatch; ++i)
        out.push_back(static_cast<std::int32_t>(camps[i].enable));
    return out;
}

RE::BSFixedString FootholdPlugin(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_index < 0 || static_cast<std::size_t>(a_index) >= rt.Sim().footholds().size()) return "";
    return rt.Sim().footholds()[static_cast<std::size_t>(a_index)].plugin.c_str();
}

bool FootholdOpposite(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_index < 0 || static_cast<std::size_t>(a_index) >= rt.Sim().footholds().size()) return false;
    return rt.Sim().footholds()[static_cast<std::size_t>(a_index)].opposite;
}

void SetFootholdsActive(std::monostate, std::int32_t a_start, std::vector<std::int32_t> a_active) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_start < 0) return;
    auto& camps = rt.Sim().footholds();
    bool changed = false;
    int on = 0;
    for (std::size_t k = 0; k < a_active.size() && static_cast<std::size_t>(a_start) + k < camps.size(); ++k) {
        auto& c = camps[static_cast<std::size_t>(a_start) + k];
        const bool now = a_active[k] != 0;
        changed |= c.active != now;
        c.active = now;
    }
    for (const auto& c : camps) on += c.active ? 1 : 0;
    if (changed) {
        rt.Sim().markProvincesStale();
        Log("Footholds: " + std::to_string(on) + " of " + std::to_string(camps.size()) + " Minutemen camps are up");
    }
}

// Which sites' map markers are off in the game (a ship that moved on, a place destroyed):
// they hold no ground. A change draws the war map's ground afresh.
void SetSitesGone(std::monostate, std::int32_t a_start, std::vector<std::int32_t> a_gone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_start < 0) return;
    auto& sites = rt.Sim().sites();
    bool changed = false;
    for (std::size_t k = 0; k < a_gone.size() && static_cast<std::size_t>(a_start) + k < sites.size(); ++k) {
        auto& s = sites[static_cast<std::size_t>(a_start) + k];
        // a marker off means the place moved on (the USS Constitution) only where no
        // people of its own are placed there; a camp whose marker is off but whose people
        // stand there holds its ground (seen 2026-11-15: Camp Kendall's raiders)
        const bool g = a_gone[k] != 0 && s.folkOut + s.folkIn == 0 && s.people.empty();
        changed |= s.gone != g;
        s.gone = g;
    }
    if (changed) rt.Sim().markProvincesStale();
}

void SetNativeGone(std::monostate, RE::BSFixedString a_native, bool a_gone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setNativeGone(a_native.c_str(), a_gone);
}

void SetSitesSeen(std::monostate, std::int32_t a_start, std::vector<std::int32_t> a_seen) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || a_start < 0) return;
    const std::size_t n = rt.Sim().sites().size();
    if (g_siteSeen.size() != n) g_siteSeen.assign(n, -1);
    for (std::size_t k = 0; k < a_seen.size() && static_cast<std::size_t>(a_start) + k < n; ++k)
        g_siteSeen[static_cast<std::size_t>(a_start) + k] = a_seen[k] != 0 ? 1 : 0;
}

std::vector<RE::BSFixedString> MapSites(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    rt.Sim().ensureProvinces();
    const auto& sim = rt.Sim();
    const auto& cells = sim.provinces();
    std::string line;
    std::size_t inLine = 0;
    const auto& all = sim.sites();
    for (std::size_t si = 0; si < all.size(); ++si) {
        const auto& s = all[si];
        if (s.skipped) continue;
        // as the Pip-Boy: not found yet, destroyed (the Prydwen), or a marker that moved
        // on (the USS Constitution has three) is not on the map
        if (si < g_siteSeen.size() && g_siteSeen[si] == 0) continue;
        std::string holder;
        const int cell = sim.provinceAt(s.pos);
        if (cell >= 0 && static_cast<std::size_t>(cell) < cells.size()) {
            holder = sim.provinceOwnerName(cells[static_cast<std::size_t>(cell)]);
        }
        std::string name = s.name;
        std::replace(name.begin(), name.end(), '|', '/');
        std::replace(name.begin(), name.end(), ';', ',');
        if (inLine > 0) line += ';';
        line += name + "|" + Num(s.pos.x) + "|" + Num(s.pos.y) + "|" + std::to_string(s.kind) + "|" + holder + "|" +
                siteRoleName(s.role) + "|" + std::to_string(static_cast<int>(std::floor(s.stage)));
        if (++inLine == kSitesPerLine) {
            out.emplace_back(line.c_str());
            line.clear();
            inLine = 0;
        }
    }
    // camps another mod gives us, with the Pip-Boy's Minutemen icon (57)
    for (const auto& c : sim.footholds()) {
        if (!c.active) continue;
        if (inLine > 0) line += ';';
        line += c.name + "|" + Num(c.pos.x) + "|" + Num(c.pos.y) + "|57|minutemen|camp|0";
        if (++inLine == kSitesPerLine) {
            out.emplace_back(line.c_str());
            line.clear();
            inLine = 0;
        }
    }
    if (inLine > 0) out.emplace_back(line.c_str());
    return out;
}

// How dangerous each cell of the province grid is, for colouring every road on the map
// (seen 2026-11-15: the network's 84 roads are a few of the map's many): one string per
// row (as MapProvinces, row 0 the southern edge), a digit per cell: 0 quiet (Threat Index
// under 2), 1..3 dangerous.
std::vector<RE::BSFixedString> MapDanger(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    rt.Sim().ensureProvinces();
    const auto& sim = rt.Sim();
    const int side = sim.provinceSide();
    if (side <= 0) return out;
    const Vec2 lo = sim.provinceMin(), hi = sim.provinceMax();
    const double cw = (hi.x - lo.x) / side, ch = (hi.y - lo.y) / side;
    for (int y = 0; y < side; ++y) {
        std::string row(static_cast<std::size_t>(side), '0');
        for (int x = 0; x < side; ++x) {
            const Vec2 c{lo.x + (x + 0.5) * cw, lo.y + (y + 0.5) * ch};
            const double v = sim.threat().samplePoint(c).value;
            int level = v < 2.0 ? 0 : v < 3.0 ? 1 : v < 4.0 ? 2 : 3;
            const int place = sim.placeDangerAt(c);  // people of a place who stand outdoors
            if (place >= 2) level = std::max(level, place - 1);
            row[static_cast<std::size_t>(x)] = static_cast<char>('0' + level);
        }
        out.emplace_back(row.c_str());
    }
    return out;
}

bool BreakOut(std::monostate, RE::BSFixedString a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return false;
    const bool done = rt.Sim().breakOut(rt.Sim().findZone(a_zone.c_str()));
    for (auto& e : rt.Sim().drainEvents()) rt.Pending().push_back(std::move(e));
    return done;
}

// What moves on the war map, kLinesPerString entries per string joined by ';':
//   "r|x1|y1|x2|y2|state"   a road: 0 ours and quiet (solid blue), 1..3 dangerous (red dashes)
//   "a|faction|men|x,y,x,y" a march arrow along its road ("minutemen" ours; theirs only when known)
//   "c|x|y|radius"          how far a post of ours watches
constexpr std::size_t kLinesPerString = 30;

std::vector<RE::BSFixedString> MapLines(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    rt.Sim().ensureProvinces();
    rt.Sim().influence();
    const auto& sim = rt.Sim();
    const auto& g = rt.Graph();
    std::vector<std::string> items;  // the roads themselves are coloured from MapDanger and the influence
    (void)g;
    for (const auto& arrow : sim.mapArrows()) {
        const std::string who = arrow.owner == 0 ? std::string("minutemen") : MapSide(sim, sim.provinceOwnerName(arrow.owner));
        if (who.empty()) continue;
        std::string pts;
        for (const auto& p : arrow.path) pts += (pts.empty() ? "" : ",") + Num(p.x) + "," + Num(p.y);
        items.push_back("a|" + who + "|" + Num(arrow.men) + "|" + pts);
    }
    for (const auto& [c, r] : sim.intelRings()) items.push_back("c|" + Num(c.x) + "|" + Num(c.y) + "|" + Num(r));
    std::string line;
    std::size_t inLine = 0;
    for (const auto& it : items) {
        if (inLine > 0) line += ';';
        line += it;
        if (++inLine == kLinesPerString) {
            out.emplace_back(line.c_str());
            line.clear();
            inLine = 0;
        }
    }
    if (inLine > 0) out.emplace_back(line.c_str());
    return out;
}

// The Commonwealth at a glance, when nothing is picked.
RE::BSFixedString MapSummary(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto& sim = rt.Sim();
    int ours = 0, enemy = 0, vacant = 0, attacked = 0;
    for (const auto& z : sim.threat().zones()) {
        if (z.skipped || (z.activity <= 0.0 && !z.playerHeld && !z.vacant)) continue;
        if (z.playerHeld) ++ours;
        else if (z.vacant) ++vacant;
        else ++enemy;
        if (z.underAttack) ++attacked;
    }
    int armies = 0, convoys = 0;
    for (const auto& c : sim.caravans()) (c.march ? armies : convoys) += 1;
    int occupied = 0;
    for (const auto& s : sim.settlements()) occupied += s.occupied ? 1 : 0;
    const std::string text = "The Commonwealth\nOur sectors: " + std::to_string(ours) + "\nEnemy sectors: " + std::to_string(enemy) +
                             "\nNo man's land: " + std::to_string(vacant) + "\nUnder attack: " + std::to_string(attacked) +
                             "\nBattles: " + std::to_string(sim.battleIds().size()) + "\nArmies marching: " + std::to_string(armies) +
                             "\nConvoys: " + std::to_string(convoys) + "\nOccupied settlements: " + std::to_string(occupied) +
                             "\nReserve: " + Num(sim.manpower()) + " men\n\nPick ground or a marker to see it.";
    // (the colour key is drawn under this, beside the map: seen 2026-11-15, on the map
    // it hid the ground it explained)
    return text.c_str();
}
// The key that opens the command window (balance.json menuKey), 0 none.
std::int32_t MenuKey(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().balance().menuKey : 121;
}

// Holotape Battle page: Minutemen from the pool into a battle; how many went.
float ReinforceBattle(std::monostate, std::int32_t a_battle, float a_minutemen) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().reinforceBattle(static_cast<std::uint32_t>(a_battle), a_minutemen))
                       : 0.0f;
}

// Holotape garrison menu: the places that can hold soldiers: first the sectors we
// hold (zone ids, GarrisonSectorCount of them), then our settlements that are not
// occupied (node ids).
std::vector<RE::BSFixedString> GarrisonPlaces(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    if (!rt.Loaded()) return out;
    for (const auto& z : rt.Sim().threat().zones())
        if (z.playerHeld && !z.skipped) out.emplace_back(z.id.c_str());
    for (const NodeIndex n : rt.Sim().ownedSettlements()) {
        if (n >= rt.Graph().nodeCount()) continue;
        const std::string& id = rt.Graph().node(n).id;
        const SettlementState* s = rt.Sim().settlement(id);
        if (!s || !s->occupied) out.emplace_back(id.c_str());
    }
    return out;
}

std::int32_t GarrisonSectorCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::int32_t n = 0;
    if (rt.Loaded())
        for (const auto& z : rt.Sim().threat().zones()) n += z.playerHeld && !z.skipped ? 1 : 0;
    return n;
}

// Soldiers stationed in one of our settlements.
float SettlementGarrison(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const SettlementState* s = rt.Loaded() ? rt.Sim().settlement(a_node.c_str()) : nullptr;
    return s ? static_cast<float>(s->garrison) : 0.0f;
}

// Soldiers stationed in a sector we hold (0 if not ours).
float ZoneGarrison(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& zones = rt.Sim().threat().zones();
    if (!rt.Loaded() || a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size()) return 0.0f;
    const auto& z = zones[static_cast<std::size_t>(a_zone)];
    return z.playerHeld ? static_cast<float>(z.garrison) : 0.0f;
}

std::int32_t ZoneCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return static_cast<std::int32_t>(rt.Sim().threat().zones().size());
}

RE::BSFixedString ZoneId(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& zones = rt.Sim().threat().zones();
    return a_zone >= 0 && static_cast<std::size_t>(a_zone) < zones.size()
               ? zones[static_cast<std::size_t>(a_zone)].id.c_str() : "";
}

// The lair that feeds a sector ("" if none): its Location names the sector in menus.
RE::BSFixedString ZoneLair(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    for (NodeIndex i = 0; i < rt.Graph().nodeCount(); ++i)
        if (rt.Sim().zoneOfLair(i) == a_zone) return rt.Graph().node(i).id.c_str();
    return "";
}

// Display name: the lair's name, else the zone's "name", else its id.
RE::BSFixedString ZoneName(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& zones = rt.Sim().threat().zones();
    return a_zone >= 0 && static_cast<std::size_t>(a_zone) < zones.size() ? rt.Sim().zoneName(a_zone).c_str() : "";
}

std::int32_t FindZone(std::monostate, RE::BSFixedString a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Sim().findZone(a_zone.c_str());
}

bool ZoneUnderAttack(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& zones = rt.Sim().threat().zones();
    return a_zone >= 0 && static_cast<std::size_t>(a_zone) < zones.size() &&
           zones[static_cast<std::size_t>(a_zone)].underAttack;
}

bool WithdrawZone(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().withdrawZone(a_zone);
}

bool DefendZone(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().playerDefendsZone(a_zone);
}

bool ResolveZoneBattle(std::monostate, std::int32_t a_zone, bool a_won, float a_garrisonLost) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().resolveZoneBattle(a_zone, a_won, a_garrisonLost);
}

// ------------------------------------------------------------- settlements
// Occupied only in the simulation: the workshop keeps
// its owner and settlers. Settlements are addressed by roads.json node id.

bool SettlementOccupied(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().isOccupied(rt.Graph().find(a_node.c_str()));
}

bool SettlementUnderAttack(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* s = rt.Loaded() ? rt.Sim().settlement(a_node.c_str()) : nullptr;
    return s && s->underAttack;
}

// The defence of a settlement being fought out in rounds (its attack came due while
// the player was away), 0 if none: walking in then fights it in 3D (seen 2026-11-15
// at Graygarden: the battle was on and no enemy was there).
std::int32_t SettlementBattle(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    if (n == kInvalidNode) return 0;
    for (const auto& b : rt.Sim().battles())
        if (b.node == n && b.kind == BattleKind::SettlementDefense && b.outcome == BattleOutcome::Ongoing)
            return static_cast<std::int32_t>(b.id);
    return 0;
}

std::int32_t OccupiedCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? rt.Sim().occupiedCount() : 0;
}

RE::BSFixedString SettlementEnemy(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* s = rt.Loaded() ? rt.Sim().settlement(a_node.c_str()) : nullptr;
    return s ? s->attacker.c_str() : "";
}

float Occupiers(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* s = rt.Loaded() ? rt.Sim().settlement(a_node.c_str()) : nullptr;
    return s && s->occupied ? static_cast<float>(s->occupiers) : 0.0f;
}

void SetSettlementDefense(std::monostate, RE::BSFixedString a_node, float a_rating, float a_settlers) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setSettlementDefense(a_node.c_str(), a_rating, a_settlers);
}

void SetSettlementHappiness(std::monostate, RE::BSFixedString a_node, float a_happiness) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (rt.Loaded()) rt.Sim().setSettlementHappiness(a_node.c_str(), a_happiness);
}

bool SettlementUprisingUnderWay(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().uprisingUnderWay(a_node.c_str());
}

bool SettlementUprising(std::monostate, RE::BSFixedString a_node) {  // console tests
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().settlementUprising(a_node.c_str())) return false;
    FlushEvents(rt);
    return true;
}

float AssignSettlementGarrison(std::monostate, RE::BSFixedString a_node, float a_troops) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().assignSettlementGarrison(a_node.c_str(), a_troops)) : 0.0f;
}

bool AttackSettlement(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().attackSettlement(a_node.c_str())) return false;
    FlushEvents(rt);
    return true;
}

bool WithdrawSettlement(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().withdrawSettlement(a_node.c_str())) return false;
    FlushEvents(rt);
    return true;
}

std::int32_t OrderLiberation(std::monostate, RE::BSFixedString a_node, float a_minutemen, float a_synths, std::int32_t a_plan) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto id = rt.Sim().orderLiberation(a_node.c_str(), a_minutemen, a_synths, PlanOf(a_plan));
    FlushEvents(rt);
    return id ? static_cast<std::int32_t>(*id) : 0;
}

bool DamageOccupiers(std::monostate, RE::BSFixedString a_node, float a_share) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().damageOccupiers(a_node.c_str(), a_share)) return false;
    FlushEvents(rt);
    return true;
}

bool PlayerDefendsSettlement(std::monostate, RE::BSFixedString a_node, bool a_present) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().playerDefendsSettlement(a_node.c_str(), a_present);
}

bool ResolveSettlementBattle(std::monostate, RE::BSFixedString a_node, bool a_won) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || !rt.Sim().resolveSettlementBattle(a_node.c_str(), a_won)) return false;
    FlushEvents(rt);
    return true;
}

bool DamageAttackers(std::monostate, RE::BSFixedString a_node, float a_share) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().damageAttackers(a_node.c_str(), a_share);
}

float SettlementAttackers(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().settlementAttackers(a_node.c_str())) : 0.0f;
}

// Pip-Boy map: an occupied settlement reads "<Name> - OCCUPIED".
// Settlement markers show the Location's name (with its population and
// happiness), so both the Location and the marker's own map data are renamed.
// Assigned directly, never with TESFullName::SetFullName: that flags the form as
// changed and the game would save the name for good. Not saved, so the Controller
// sets it again after every load. Runs on the main thread (bound non-tasklet).
constexpr std::string_view kOccupiedSuffix = " - OCCUPIED";

// Adds or strips the suffix; returns whether the name changed.
bool SetOccupiedName(RE::BGSLocalizedString& a_name, bool a_occupied) {
    const std::string current(a_name.c_str() ? a_name.c_str() : "");
    if (current.empty()) return false;  // the marker has no name of its own
    const bool marked = current.ends_with(kOccupiedSuffix);
    if (a_occupied && !marked) {
        a_name = current + std::string(kOccupiedSuffix);
    } else if (!a_occupied && marked) {
        a_name = current.substr(0, current.size() - kOccupiedSuffix.size());
    } else {
        return false;
    }
    return true;
}

// The Pip-Boy copies marker names into its own map data at load, so a rename after
// that only shows after the next load. This changes the copied "Name" of one marker
// in place. Rebuilding the whole map data froze the Pip-Boy (2026-10-31), so it only
// reads the data and writes one string; every object is checked against its vtable
// first and anything unexpected is logged and left alone.
void UpdatePipboyMarkerName(const RE::MapMarkerData* a_data, const std::string& a_name) {
    auto* mgr = RE::PipboyDataManager::GetSingleton();
    if (!mgr || !a_data) return;
    const auto& markers = mgr->mapData.travelLocationsMarkers;
    const auto it = markers.find(a_data);
    if (it == markers.end() || !it->second) {
        Log("Pip-Boy: marker not in the map data (not discovered yet?)");
        return;
    }
    auto* obj = it->second;
    const auto vtableOf = [](const void* a_p) { return *static_cast<const std::uintptr_t*>(a_p); };
    if (vtableOf(obj) != RE::VTABLE::PipboyObject[0].address()) {
        Log("Pip-Boy: unexpected marker object, name not changed");
        return;
    }
    const auto member = obj->memberMap.find(RE::BSFixedString("Name"));
    if (member == obj->memberMap.end() || !member->second) {
        std::string keys;
        for (const auto& [key, value] : obj->memberMap) keys += std::string(key.c_str()) + " ";
        Log("Pip-Boy: no Name member; members: " + keys);
        return;
    }
    auto* value = member->second;
    auto* text = reinterpret_cast<std::byte*>(value) + sizeof(RE::PipboyValue);  // the string after the base
    const auto vt = vtableOf(value);
    if (vt == RE::VTABLE::PipboyPrimitiveValue_BSFixedString_[0].address()) {
        *reinterpret_cast<RE::BSFixedString*>(text) = a_name;
    } else if (vt == RE::VTABLE::PipboyPrimitiveValue_BSFixedStringCS_[0].address()) {
        *reinterpret_cast<RE::BSFixedStringCS*>(text) = a_name;
    } else if (vt == RE::VTABLE::PipboyPrimitiveValue_BGSLocalizedString_[0].address()) {
        *reinterpret_cast<RE::BGSLocalizedString*>(text) = std::string_view(a_name);
    } else {
        Log("Pip-Boy: Name is not a known string type, not changed");
        return;
    }
    for (auto* v = value; v; v = v->m_parent) {  // let the Pip-Boy see the change
        v->m_isDirtyGame = true;
        v->m_isDirtyToCompanion = true;
    }
    Log("Pip-Boy: marker name set to '" + a_name + "'");
}

// a_marker: the workshop's own map marker (WorkshopScript.myMapMarker); the
// Location's worldLocMarker is used if it is None.
bool MarkOccupied(std::monostate, RE::BGSLocation* a_loc, RE::TESObjectREFR* a_marker, bool a_occupied) {
    if (!a_loc) return false;
    auto& locName = static_cast<RE::TESFullName*>(a_loc)->fullName;
    const bool locChanged = SetOccupiedName(locName, a_occupied);
    bool markerFound = false, markerChanged = false;
    RE::NiPointer<RE::TESObjectREFR> fallback;
    if (!a_marker) {
        fallback = a_loc->worldLocMarker.get();
        a_marker = fallback.get();
    }
    if (a_marker && a_marker->extraList) {
        if (auto* extra = a_marker->extraList->GetByType<RE::ExtraMapMarker>(); extra && extra->mapMarkerData) {
            markerFound = true;
            markerChanged = SetOccupiedName(extra->mapMarkerData->fullName, a_occupied);
            if (markerChanged) {
                const char* shown = extra->mapMarkerData->fullName.c_str();
                UpdatePipboyMarkerName(extra->mapMarkerData, shown ? shown : "");
            }
        }
    }
    if (locChanged || markerChanged || (a_occupied && !markerFound))
        Log(std::string("MarkOccupied ") + (a_occupied ? "on" : "off") + ": location '" +
            (locName.c_str() ? locName.c_str() : "") + "', marker " +
            (markerFound ? (markerChanged ? "renamed" : "has no own name") : "not found"));
    return locChanged || markerChanged;
}


// ------------------------------------------------------------- lair sweep
// A lair taken by an ordered assault while the player was away: when he walks in,
// its generic enemies are found dead.

bool LairNeedsSweep(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() && rt.Sim().lairNeedsSweep(a_lair.c_str());
}

bool LairSwept(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().lairSwept(a_lair.c_str());
    Log(std::string("Sweep closed: ") + a_lair.c_str() + (ok ? "" : " (was not waiting)"));
    return ok;
}

bool RequestSweep(std::monostate, RE::BSFixedString a_lair) {  // console tests
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().requestSweep(a_lair.c_str());
    Log(std::string("Sweep armed: ") + a_lair.c_str() + (ok ? "" : " (refused: not a lair we hold)"));
    return ok;
}

// Logs whenever the number of lairs waiting for a sweep changes (diagnostics).
std::int32_t SweepPendingCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::int32_t n = 0;
    std::string ids;
    for (const auto& z : rt.Sim().threat().zones()) {
        if (!z.sweepPending) continue;
        ++n;
        ids += " " + z.id;
    }
    static std::int32_t last = -1;
    if (n != last) {
        Log("Sweep check (Controller tick): " + std::to_string(n) + " waiting" + ids);
        last = n;
    }
    return n;
}

// Sectors waiting for a sweep that have no lair node (their own Location, or only an
// area): the Controller sweeps them by their Location or around their centre.
std::vector<std::int32_t> SweepZones(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    const auto& zones = rt.Sim().threat().zones();
    for (std::size_t i = 0; i < zones.size(); ++i) {
        if (!zones[i].sweepPending) continue;
        bool lair = false;
        for (NodeIndex n = 0; n < rt.Graph().nodeCount() && !lair; ++n) lair = rt.Sim().zoneOfLair(n) == static_cast<int>(i);
        if (!lair) out.push_back(static_cast<std::int32_t>(i));
    }
    return out;
}

bool ZoneSwept(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const bool ok = rt.Loaded() && rt.Sim().zoneSwept(a_zone);
    Log("Sweep closed: zone " + std::to_string(a_zone) + (ok ? "" : " (was not waiting)"));
    return ok;
}

// [x, y, radius] of a sector.
std::vector<float> ZoneArea(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& zones = rt.Sim().threat().zones();
    if (!rt.Loaded() || a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size()) return {};
    const auto& z = zones[static_cast<std::size_t>(a_zone)];
    return {static_cast<float>(z.center.x), static_cast<float>(z.center.y), static_cast<float>(z.radius)};
}

RE::BSFixedString ZoneFaction(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& zones = rt.Sim().threat().zones();
    if (!rt.Loaded() || a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size()) return "";
    return zones[static_cast<std::size_t>(a_zone)].faction.c_str();
}

// a_loc is a_parent or inside it (walks the parent chain; Papyrus' IsChild is
// ambiguous about its direction).
bool Within(const RE::BGSLocation* a_loc, const RE::BGSLocation* a_parent) {
    int depth = 0;
    for (auto* l = a_loc; l && depth < 32; l = l->parentLoc, ++depth)
        if (l == a_parent) return true;
    return false;
}

bool LocationWithin(std::monostate, RE::BGSLocation* a_loc, RE::BGSLocation* a_parent) {
    return a_loc && a_parent && Within(a_loc, a_parent);
}

// Loaded, living, generic (not unique, essential, protected or in a quest alias)
// actors hostile to the player, standing in a_lair or a location inside it. The
// caller kills them. Runs on the main thread (bound non-latent, not tasklet-safe).
// Seen 2026-11-12 (Back Street Apparel): a sweep killed the turrets and left every
// raider standing. It only looked at the actors in high process (close to the
// player) and only at those the game counts as hostile right now (they have seen
// him). Now every loaded actor list is read (high, middle high, middle low), only in
// the player's own space (his worldspace outdoors, his cell indoors).
template <class F>
void ForLoadedActors(F&& a_fn) {
    auto* lists = RE::ProcessLists::GetSingleton();
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!lists || !player) return;
    const RE::TESObjectCELL* here = player->GetParentCell();
    if (!here) return;
    for (const auto* arr : {&lists->highActorHandles, &lists->middleHighActorHandles, &lists->middleLowActorHandles}) {
        for (const auto& handle : *arr) {
            const auto ptr = handle.get();
            RE::Actor* a = ptr.get();
            if (!a || a == player || a->IsDead(false)) continue;
            const RE::TESObjectCELL* cell = a->GetParentCell();
            if (!cell) continue;
            const bool same = here->IsExterior() ? (cell->IsExterior() && cell->worldSpace == here->worldSpace) : cell == here;
            if (same) a_fn(a);
        }
    }
}

// Seen 2026-11-13: the faction sweep found no raider at all. The base record of a
// leveled actor need not list the faction (it comes from its template); the
// engine's own per-actor check knows it, and also sees a captive taken out of it.
bool OfFaction(RE::Actor* a_actor, const RE::TESFaction* a_faction) {
    if (!a_faction) return false;
    if (a_actor->IsInFaction(a_faction)) return true;
    auto* npc = a_actor->GetNPC();
    return npc && npc->IsInFaction(a_faction);
}

// An automated turret (keyword ActorTypeTurret on the actor's base or race).
bool IsTurret(RE::Actor* a_actor) {
    constexpr RE::TESFormID kActorTypeTurret = 0x000B2BF3;
    const auto* npc = a_actor->GetNPC();
    if (npc && npc->HasKeywordID(kActorTypeTurret)) return true;
    return a_actor->race && a_actor->race->HasKeywordID(kActorTypeTurret);
}

// Calmed (aggression 0): a captive who gave up. Seen 2026-11-13 at the USS Riptide:
// two captives (still of the faction on their base record) came back from every
// sweep, a fifth of a second each tick.
bool Calmed(RE::Actor* a_actor) {
    static RE::ActorValueInfo* const aggression = [] {
        auto* av = RE::ActorValue::GetSingleton();
        return av ? av->aggression : nullptr;
    }();
    return aggression && a_actor->GetActorValue(*aggression) <= 0.0f;
}

// Not to be handed to Papyrus: being removed (disabled, deleted).
bool Gone(RE::Actor* a_actor) {
    return a_actor->IsDisabled() || a_actor->IsDeleted();
}

// Seen 2026-11-13 (Back Street Apparel, won): the game crashed while a list of three
// raiders was turned into Papyrus objects. Sweep lists now go to Papyrus as form ids
// (Game.GetForm there, ActorsOf in the Controller), as item lists already do.
std::vector<std::int32_t> IdsOf(const std::vector<RE::Actor*>& a_actors) {
    std::vector<std::int32_t> out;
    out.reserve(a_actors.size());
    for (auto* a : a_actors) out.push_back(static_cast<std::int32_t>(a->GetFormID()));
    return out;
}

// Inside a_lair: generic actors hostile to the player now, of a_faction (may be
// None), or turrets (seen 2026-11-13: turrets that had not seen the player yet
// counted as not hostile and were left).
std::vector<std::int32_t> SweepTargets(std::monostate, RE::BGSLocation* a_lair, RE::TESFaction* a_faction) {
    std::vector<RE::Actor*> out;
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!a_lair || !player) return {};
    int inside = 0, named = 0, quest = 0, friendly = 0;
    ForLoadedActors([&](RE::Actor* a) {
        if (!Within(a->GetCurrentLocation(), a_lair)) return;
        ++inside;
        const auto* npc = a->GetNPC();
        if (!npc || npc->IsUnique() || npc->IsEssential() || npc->IsProtected()) {
            ++named;
            return;
        }
        if (a->extraList && a->extraList->HasType(RE::EXTRA_DATA_TYPE::kAliasInstanceArray)) {
            ++quest;
            return;
        }
        if (Gone(a) || Calmed(a) ||
            (!a->GetHostileToActor(player) && !OfFaction(a, a_faction) && !IsTurret(a))) {  // settlers, our men, captives
            ++friendly;
            return;
        }
        out.push_back(a);
    });
    if (inside > 0) {  // only when something is there, and only when it changed (it ran every tick)
        const std::string line = "Sweep " + std::string(RE::TESFullName::GetFullName(*a_lair)) + ": " +
                                 std::to_string(inside) + " alive inside, " + std::to_string(out.size()) +
                                 " to kill, skipped " + std::to_string(named) + " named/essential, " +
                                 std::to_string(quest) + " in quests, " + std::to_string(friendly) + " not hostile";
        static std::string last;
        if (line != last) Log(line);
        last = line;
    }
    return IdsOf(out);
}

// Generic actors of a_faction (by their base's faction list) within a_radius of
// (x, y): the sector's own enemies, whether or not they have seen the player yet.
// Captives (calmed) and those being removed are left out.
std::vector<std::int32_t> SweepTargetsNear(std::monostate, float a_x, float a_y, float a_radius, RE::TESFaction* a_faction) {
    std::vector<RE::Actor*> out;
    if (!a_faction) return {};
    const RE::NiPoint3 c{a_x, a_y, 0.0f};
    int inside = 0;
    ForLoadedActors([&](RE::Actor* a) {
        const float dx = a->data.location.x - c.x, dy = a->data.location.y - c.y;
        if (dx * dx + dy * dy > a_radius * a_radius) return;
        auto* npc = a->GetNPC();
        if (!npc || !OfFaction(a, a_faction)) return;
        ++inside;
        if (npc->IsUnique() || npc->IsEssential() || npc->IsProtected()) return;
        if (a->extraList && a->extraList->HasType(RE::EXTRA_DATA_TYPE::kAliasInstanceArray)) return;
        if (Gone(a) || Calmed(a)) return;
        out.push_back(a);
    });
    if (inside > 0) {  // only when it changed: no man's land by area asks every tick
        const std::string line = "Sweep around " + std::to_string(static_cast<int>(a_x)) + ", " +
                                 std::to_string(static_cast<int>(a_y)) + ": " + std::to_string(inside) +
                                 " of the faction there, " + std::to_string(out.size()) + " to kill";
        static std::string last;
        if (line != last) Log(line);
        last = line;
    }
    return IdsOf(out);
}

// Loaded, living actors of a_faction (by their base's faction list) within a_radius
// of a_center, not hostile to the player: Minutemen the player brought to a
// liberation fight. Main thread, like SweepTargets.
std::int32_t AlliesNear(std::monostate, RE::TESFaction* a_faction, RE::TESObjectREFR* a_center, float a_radius) {
    auto* lists = RE::ProcessLists::GetSingleton();
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!a_faction || !a_center || !lists || !player) return 0;
    const RE::NiPoint3 center = a_center->data.location;
    std::int32_t n = 0;
    for (const auto& handle : lists->highActorHandles) {
        const auto ptr = handle.get();
        RE::Actor* a = ptr.get();
        if (!a || a == player || a->IsDead(false)) continue;
        auto* npc = a->GetNPC();
        if (!npc || !npc->IsInFaction(a_faction) || a->GetHostileToActor(player)) continue;
        if (a->data.location.GetDistance(center) <= a_radius) ++n;
    }
    static std::int32_t last = -1;
    if (n != last) {  // log changes only
        Log("Allies near (" + std::string(RE::TESFullName::GetFullName(*a_faction)) + "): " + std::to_string(n));
        last = n;
    }
    return n;
}

void SetRecruitment(std::monostate, std::int32_t a_settlements, float a_bonus) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    static std::int32_t lastSettlements = -1;
    static float lastBonus = -1.0f;
    if (a_settlements != lastSettlements || a_bonus != lastBonus) {  // log changes only
        Log("Recruitment: " + std::to_string(a_settlements) + " settlements, bonus " + std::to_string(a_bonus) +
            ", manpower " + std::to_string(rt.Sim().manpower()));
        lastSettlements = a_settlements;
        lastBonus = a_bonus;
    }
    rt.Sim().setRecruitment(a_settlements, a_bonus);
}

// ---- tick timer: how long the Controller's tick takes, part by part (real time, so
// it includes waiting for the script engine, which other mods share), and how long
// the DLL held the simulation. A slow tick is logged at once; a summary every
// kPerfWindow ticks.
namespace perf {
using Clock = std::chrono::steady_clock;
constexpr int kPerfWindow = 12;      // one minute at the default 5 s tick
constexpr double kSlowTickMs = 250.0;
struct Stat {
    double sum = 0.0;
    double max = 0.0;
};
std::mutex g_mutex;
Clock::time_point g_last{};
std::vector<std::pair<std::string, double>> g_parts;  // this tick
std::unordered_map<std::string, Stat> g_window;
double g_tickSum = 0.0, g_tickMax = 0.0;
int g_ticks = 0;
std::uint64_t g_lockNs = 0, g_holds = 0;

std::string Ms(double ms) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.1f", ms);
    return buf;
}
}  // namespace perf

// Dead / alive (not disabled) counts of a group in one call: Papyrus asking each actor
// waits a frame per actor (measured 2026-11-13: a liberation fight cost ~450 ms a tick).
std::int32_t GroupDead(std::monostate, std::vector<RE::Actor*> a_group) {
    std::int32_t n = 0;
    for (auto* a : a_group)
        if (a && a->IsDead(false)) ++n;
    return n;
}

std::int32_t GroupAlive(std::monostate, std::vector<RE::Actor*> a_group) {
    std::int32_t n = 0;
    for (auto* a : a_group)
        if (a && !a->IsDead(false) && !a->IsDisabled()) ++n;
    return n;
}

// [x, y, z, outdoors (1: in the Commonwealth worldspace)] of the player, read once per
// tick. Papyrus' GetPositionX / GetWorldSpace each wait for the game's main thread (a
// frame each): a dozen of them per tick cost a quarter of a second.
std::vector<float> PlayerSpot(std::monostate) {
    auto* player = RE::PlayerCharacter::GetSingleton();
    if (!player) return {0.0f, 0.0f, 0.0f, 0.0f};
    const auto* cell = player->GetParentCell();
    const bool outdoors = cell && cell->IsExterior() && cell->worldSpace && cell->worldSpace->GetFormID() == 0x3C;
    const auto& p = player->data.location;
    {
        auto& rt = Runtime::Get();  // the General in a sector cut off keeps its men going
        std::scoped_lock lock(rt.Mutex());
        if (rt.Loaded()) rt.Sim().setPlayerSpot({p.x, p.y}, outdoors);
    }
    return {p.x, p.y, p.z, outdoors ? 1.0f : 0.0f};
}

void PerfStart(std::monostate) {
    std::scoped_lock lock(perf::g_mutex);
    perf::g_parts.clear();
    perf::g_last = perf::Clock::now();
}

// The part that just finished (time since the last mark).
void PerfMark(std::monostate, RE::BSFixedString a_part) {
    std::scoped_lock lock(perf::g_mutex);
    const auto now = perf::Clock::now();
    const double ms = std::chrono::duration<double, std::milli>(now - perf::g_last).count();
    perf::g_last = now;
    perf::g_parts.emplace_back(a_part.c_str(), ms);
}

void PerfEnd(std::monostate) {
    std::uint64_t ns = 0, holds = 0;
    {
        auto& rt = Runtime::Get();
        std::scoped_lock simLock(rt.Mutex());
        rt.Mutex().takeStats(ns, holds);
    }
    std::scoped_lock lock(perf::g_mutex);
    double total = 0.0;
    for (const auto& p : perf::g_parts) total += p.second;
    perf::g_lockNs += ns;
    perf::g_holds += holds;
    if (total >= perf::kSlowTickMs) {
        auto parts = perf::g_parts;
        std::sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        std::string line = "Perf: slow tick " + perf::Ms(total) + " ms:";
        for (std::size_t i = 0; i < parts.size() && i < 4; ++i) line += " " + parts[i].first + " " + perf::Ms(parts[i].second);
        Log(line);
    }
    for (const auto& p : perf::g_parts) {
        auto& s = perf::g_window[p.first];
        s.sum += p.second;
        s.max = std::max(s.max, p.second);
    }
    perf::g_tickSum += total;
    perf::g_tickMax = std::max(perf::g_tickMax, total);
    if (++perf::g_ticks < perf::kPerfWindow) return;
    std::vector<std::pair<std::string, perf::Stat>> parts(perf::g_window.begin(), perf::g_window.end());
    std::sort(parts.begin(), parts.end(), [](const auto& a, const auto& b) { return a.second.sum > b.second.sum; });
    std::string line = "Perf (" + std::to_string(perf::g_ticks) + " ticks): tick avg " +
                       perf::Ms(perf::g_tickSum / perf::g_ticks) + " ms, max " + perf::Ms(perf::g_tickMax) +
                       " ms; DLL held the simulation " + perf::Ms(static_cast<double>(perf::g_lockNs) / 1e6) +
                       " ms in " + std::to_string(perf::g_holds) + " calls; slowest:";
    for (std::size_t i = 0; i < parts.size() && i < 4; ++i)
        line += " " + parts[i].first + " " + perf::Ms(parts[i].second.sum / perf::g_ticks) + "/" +
                perf::Ms(parts[i].second.max);
    Log(line);
    perf::g_window.clear();
    perf::g_tickSum = perf::g_tickMax = 0.0;
    perf::g_ticks = 0;
    perf::g_lockNs = perf::g_holds = 0;
}

// Diagnostics for recruiting (DPLC:Debug.Recruit): one line per check, also logged.
void NoteDiagnostic(std::monostate, RE::BSFixedString a_line) {
    Log(std::string("Diag: ") + a_line.c_str());
}

float Manpower(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().manpower()) : 0.0f;
}

float AssignGarrison(std::monostate, std::int32_t a_zone, float a_troops) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? static_cast<float>(rt.Sim().assignGarrison(a_zone, a_troops)) : 0.0f;
}

RE::BSFixedString WarReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? Shown("sectors", warReport(rt.Sim())) : "Uplink dead. Blame the Pentagon.";
}

// Lairs, in roads.json order (a handful, so the Controller can match a Location).
std::int32_t LairCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::int32_t n = 0;
    for (NodeIndex i = 0; i < rt.Graph().nodeCount(); ++i) n += rt.Graph().node(i).kind == NodeKind::Lair;
    return n;
}

RE::BSFixedString LairAt(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::int32_t n = 0;
    for (NodeIndex i = 0; i < rt.Graph().nodeCount(); ++i) {
        if (rt.Graph().node(i).kind != NodeKind::Lair) continue;
        if (n++ == a_index) return rt.Graph().node(i).id.c_str();
    }
    return "";
}

// Other mods (docs/DESIGN.md, compatibility). Phase 1 only records and logs them;
// the Controller reports plugins found with Game.IsPluginInstalled.
void NoteMod(std::monostate, RE::BSFixedString a_name) {
    Log(std::string("Compatibility: found ") + a_name.c_str());
}

// ------------------------------------------------------------- events

std::int32_t EventCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return static_cast<std::int32_t>(rt.Pending().size());
}

// Removes only the first `a_count` events: anything that arrived while Papyrus was
// reading them stays queued for the next pass.
void ClearEvents(std::monostate, std::int32_t a_count) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    auto& pending = rt.Pending();
    const auto n = std::min<std::size_t>(pending.size(), static_cast<std::size_t>(std::max(0, a_count)));
    pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(n));
}

std::int32_t EventType_(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<std::int32_t>(e->type) : -1;
}

std::int32_t EventCaravan(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<std::int32_t>(e->caravan) : 0;
}

// War events: the sector index (-1 otherwise) and the event's flag (ZoneTaken:
// routed, ZoneLost: withdrawn).
std::int32_t EventZone(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? e->zone : -1;
}

bool EventFlag(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e && e->flag;
}

float EventHoldHours(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<float>(e->holdHours) : 0.0f;
}

std::int32_t EventBattle(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<std::int32_t>(e->battle) : 0;
}

// Troops in the event (our men left, or an enemy relief army's men).
float EventOurs(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<float>(e->ours) : 0.0f;
}

// 0 defense, 1 assault, 2 raid, 3 checkpoint, 4 spoiling.
std::int32_t EventBattleKind(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<std::int32_t>(e->battleKind) : 0;
}

// 0 ongoing, 1 won, 2 lost, 3 routed, 4 withdrew.
std::int32_t EventOutcome(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<std::int32_t>(e->outcome) : 0;
}

std::int32_t EventRound(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? e->round : 0;
}

// What happened in the round (battleNote), "" if none.
RE::BSFixedString EventNote(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? e->note.c_str() : "";
}

// [our troops, enemy estimate (fog of war), morale]
std::vector<float> EventBattleNumbers(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    if (!e) return {};
    return {static_cast<float>(e->ours), static_cast<float>(e->enemyEstimate), static_cast<float>(e->morale)};
}

float EventWinChance(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? static_cast<float>(e->winChance) : 0.0f;
}

std::vector<float> EventPosition(std::monostate, std::int32_t i) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* e = EventAt(i);
    if (!e) return {};
    double z = 0.0;
    if (e->node != kInvalidNode && e->node < rt.Graph().nodeCount()) z = rt.Graph().node(e->node).z;
    return {static_cast<float>(e->pos.x), static_cast<float>(e->pos.y), static_cast<float>(z)};
}

RE::BSFixedString EventNodeId(std::monostate, std::int32_t i) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* e = EventAt(i);
    if (!e || e->node == kInvalidNode || e->node >= rt.Graph().nodeCount()) return "";
    return rt.Graph().node(e->node).id.c_str();
}

RE::BSFixedString EventFaction(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    const auto* e = EventAt(i);
    return e ? e->faction.c_str() : "";
}

RE::BSFixedString EventMessage(std::monostate, std::int32_t i) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto* e = EventAt(i);
    if (!e) return "";
    if (e->type == EventType::AmbushStarted) return sosMessage(*e, rt.Graph()).c_str();
    return "";
}

// Seen 2026-11-12: the game crashed packing these items as Forms on a script thread
// (EventItems, after a quartermaster run). Item lists now go to Papyrus as form ids;
// Papyrus turns them into Forms with Game.GetForm (FormsOf in the Controller).
std::vector<std::int32_t> EventItemIDs(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<std::int32_t> out;
    if (const auto* e = EventAt(i))
        for (const auto& s : e->cargo.stacks()) out.push_back(static_cast<std::int32_t>(s.item));
    return out;
}

std::vector<std::int32_t> EventCounts(std::monostate, std::int32_t i) {
    std::scoped_lock lock(Runtime::Get().Mutex());
    std::vector<std::int32_t> out;
    if (const auto* e = EventAt(i))
        for (const auto& s : e->cargo.stacks()) out.push_back(static_cast<std::int32_t>(s.count));
    return out;
}

// ------------------------------------------------------------- nodes & loot

RE::TESForm* NodeForm(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    if (n == kInvalidNode) return nullptr;
    return ResolveFormString(rt.Graph().node(n).form);
}

// A node's "form" as plugin file + form id, for Game.GetFormFromFile in Papyrus (the
// engine's own lookup; NodeForm depends on the TESFile layout). "" / 0 if none.
RE::BSFixedString NodeFormFile(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    std::string file;
    std::uint32_t id = 0;
    if (n == kInvalidNode || !ParseFormString(rt.Graph().node(n).form, file, id)) return "";
    return file.c_str();
}

std::int32_t NodeFormID(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    std::string file;
    std::uint32_t id = 0;
    if (n == kInvalidNode || !ParseFormString(rt.Graph().node(n).form, file, id)) return 0;
    return static_cast<std::int32_t>(id);
}

// Nearest road node to a point (for "establish checkpoint here"). "" if none in range.
RE::BSFixedString NearestNodeId(std::monostate, float a_x, float a_y, float a_maxDistance) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().nearestNode({a_x, a_y});
    if (n == kInvalidNode || distance(rt.Graph().node(n).pos, {a_x, a_y}) > a_maxDistance) return "";
    return rt.Graph().node(n).id.c_str();
}

// Settlement node closest to a point (a convoy crate's own settlement). "" if none in range.
RE::BSFixedString NearestSettlementId(std::monostate, float a_x, float a_y, float a_maxDistance) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().nearestNode({a_x, a_y}, NodeKind::Settlement);
    if (n == kInvalidNode || distance(rt.Graph().node(n).pos, {a_x, a_y}) > a_maxDistance) return "";
    return rt.Graph().node(n).id.c_str();
}

// Destinations a crate in settlement `a_origin` can send to (RoadGraph::destinationsFrom):
// how many, and the one behind slot `a_index` of the destination menu ("" past the end).
// A crate's list leaves out settlements the enemy occupies and, once the Controller
// has reported them, ones the player does not own; "" (every settlement, for
// recruiting) lists them all.
std::vector<NodeIndex> Destinations(Runtime& rt, const char* a_origin) {
    const auto& g = rt.Graph();
    auto list = g.destinationsFrom(g.find(a_origin));
    if (*a_origin && rt.Loaded()) {
        const auto& owned = rt.Sim().ownedSettlements();
        std::erase_if(list, [&](NodeIndex n) {
            return rt.Sim().isOccupied(n) ||
                   (!owned.empty() && std::find(owned.begin(), owned.end(), n) == owned.end());
        });
    }
    return list;
}

std::int32_t DestinationCount(std::monostate, RE::BSFixedString a_origin) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return static_cast<std::int32_t>(Destinations(rt, a_origin.c_str()).size());
}

RE::BSFixedString DestinationAt(std::monostate, RE::BSFixedString a_origin, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& g = rt.Graph();
    const auto list = Destinations(rt, a_origin.c_str());
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= list.size()) return "";
    return g.node(list[static_cast<std::size_t>(a_index)]).id.c_str();
}

// A settlement's Location (its name on menus) for Game.GetFormFromFile. "" / 0 if none.
RE::BSFixedString NodeLocationFile(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    std::string file;
    std::uint32_t id = 0;
    if (n == kInvalidNode || !ParseFormString(rt.Graph().node(n).location, file, id)) return "";
    return file.c_str();
}

std::int32_t NodeLocationID(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    std::string file;
    std::uint32_t id = 0;
    if (n == kInvalidNode || !ParseFormString(rt.Graph().node(n).location, file, id)) return 0;
    return static_cast<std::int32_t>(id);
}

// A sector's own Location (zones.json "location"), for sectors without a lair node.
RE::BSFixedString ZoneLocationFile(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& zones = rt.Sim().threat().zones();
    std::string file;
    std::uint32_t id = 0;
    if (a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size() ||
        !ParseFormString(zones[static_cast<std::size_t>(a_zone)].location, file, id))
        return "";
    return file.c_str();
}

std::int32_t ZoneLocationID(std::monostate, std::int32_t a_zone) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto& zones = rt.Sim().threat().zones();
    std::string file;
    std::uint32_t id = 0;
    if (a_zone < 0 || static_cast<std::size_t>(a_zone) >= zones.size() ||
        !ParseFormString(zones[static_cast<std::size_t>(a_zone)].location, file, id))
        return 0;
    return static_cast<std::int32_t>(id);
}

// ---- sectors left out when another mod owns the place (zones.json "skipWith")
// The distinct "Plugin.esm|0xID" gates, in zone order; Papyrus checks each record
// with Game.GetFormFromFile on every load and answers with SetModGate.
namespace {
std::vector<std::string> ModGates(const LogisticsSim& sim) {
    std::vector<std::string> out;
    for (const auto& z : sim.threat().zones())
        if (!z.skipWith.empty() && std::find(out.begin(), out.end(), z.skipWith) == out.end()) out.push_back(z.skipWith);
    for (const auto& s : sim.sites())  // sites.json uses the same gates (2026-11-12)
        if (!s.skipWith.empty() && std::find(out.begin(), out.end(), s.skipWith) == out.end()) out.push_back(s.skipWith);
    return out;
}
}  // namespace

std::int32_t ModGateCount(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const auto n = rt.Loaded() ? static_cast<std::int32_t>(ModGates(rt.Sim()).size()) : 0;
    Log("Mod gates: " + std::to_string(n) + " (zones " +
        std::to_string(rt.Loaded() ? rt.Sim().threat().zones().size() : 0) + ")");
    return n;
}

RE::BSFixedString ModGateFile(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const auto gates = ModGates(rt.Sim());
    std::string file;
    std::uint32_t id = 0;
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= gates.size()) return "";
    if (!ParseFormString(gates[static_cast<std::size_t>(a_index)], file, id)) {
        const auto& g = gates[static_cast<std::size_t>(a_index)];
        return g.substr(0, g.find('|')).c_str();  // "Plugin.esm": the plugin itself
    }
    return file.c_str();
}

std::int32_t ModGateID(std::monostate, std::int32_t a_index) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return 0;
    const auto gates = ModGates(rt.Sim());
    std::string file;
    std::uint32_t id = 0;
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= gates.size() ||
        !ParseFormString(gates[static_cast<std::size_t>(a_index)], file, id))
        return 0;
    return static_cast<std::int32_t>(id);
}

void SetModGate(std::monostate, std::int32_t a_index, bool a_present) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return;
    const auto gates = ModGates(rt.Sim());
    if (a_index < 0 || static_cast<std::size_t>(a_index) >= gates.size()) return;
    const auto& gate = gates[static_cast<std::size_t>(a_index)];
    rt.Sim().setModPresent(gate, a_present);
    std::string left;
    for (const auto& z : rt.Sim().threat().zones())
        if (z.skipWith == gate) left += " " + z.id;
    Log("Mod gate " + gate + (a_present ? ": found, left out:" : ": not found, kept:") + left);
}

// Sets the name `<Alias=...>` prints for one of a quest's aliases (None clears it).
// Messages do not read the live alias: they read the quest instance's stored text,
// which the engine only writes for "Stores Text" aliases, so ForceLocationTo alone
// shows "[...]". This writes that entry and marks the alias as storing text.
bool SetAliasText(std::monostate, RE::TESQuest* a_quest, std::int32_t a_aliasID, RE::TESForm* a_form) {
    if (!a_quest || a_aliasID < 0) return false;
    const auto aliasID = static_cast<std::uint32_t>(a_aliasID);
    bool known = false;
    for (auto* alias : a_quest->aliases) {
        if (alias && alias->aliasID == aliasID) {
            alias->flags.set(RE::BGSBaseAlias::FLAGS::kStoreName);
            known = true;
        }
    }
    if (!known) return false;

    RE::BGSQuestInstanceText* text = nullptr;
    for (auto* t : a_quest->instanceData) {
        if (t && t->id == a_quest->currentInstanceID) text = t;
    }
    if (!text) {
        void* mem = RE::calloc(1, sizeof(RE::BGSQuestInstanceText));
        if (!mem) return false;
        text = new (mem) RE::BGSQuestInstanceText();
        text->id = a_quest->currentInstanceID;
        a_quest->instanceData.push_back(text);
        Log("Created quest instance text " + std::to_string(text->id));
    }

    const std::uint32_t formID = a_form ? a_form->GetFormID() : 0;
    for (auto& s : text->stringData) {
        if (s.aliasID == aliasID) {
            s.fullNameFormID = formID;
            return true;
        }
    }
    text->stringData.push_back({aliasID, formID});
    return true;
}

RE::BSFixedString NodeName(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    return n == kInvalidNode ? "" : rt.Graph().node(n).name.c_str();
}

// The names of a list of order targets in one call (the command window fills its
// Target column with them on every click; one call per name made it lag).
// a_mode: 0 sectors (zone ids), 1 road nodes, 2 enemy posts ("Name (faction)").
std::vector<RE::BSFixedString> TargetNames(std::monostate, std::int32_t a_mode, std::vector<RE::BSFixedString> a_ids) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<RE::BSFixedString> out;
    out.reserve(a_ids.size());
    for (const auto& id : a_ids) {
        std::string name;
        if (a_mode == 0) {
            const int z = rt.Sim().findZone(id.c_str());
            if (z >= 0) name = rt.Sim().zoneName(z);
        } else {
            const NodeIndex n = rt.Graph().find(id.c_str());
            if (n != kInvalidNode) name = rt.Graph().node(n).name;
            if (a_mode == 2) {
                const Checkpoint* cp = rt.Loaded() ? rt.Sim().postAt(id.c_str()) : nullptr;
                name += " (" + std::string(cp ? cp->faction : "") + ")";
            }
        }
        out.emplace_back(name.c_str());
    }
    return out;
}

std::vector<RE::BSFixedString> PlanNames(std::monostate, std::vector<std::int32_t> a_plans) {
    std::vector<RE::BSFixedString> out;
    out.reserve(a_plans.size());
    for (const auto p : a_plans) out.emplace_back(planName(PlanOf(p)));
    return out;
}

// [x, y, z] of a road node (roads.json), empty if unknown.
std::vector<float> NodePosition(std::monostate, RE::BSFixedString a_node) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    const NodeIndex n = rt.Graph().find(a_node.c_str());
    if (n == kInvalidNode) return {};
    const auto& node = rt.Graph().node(n);
    return {static_cast<float>(node.pos.x), static_cast<float>(node.pos.y), static_cast<float>(node.z)};
}

// Lair (with stolen cargo) closest to a point, within radius. "" if none.
RE::BSFixedString LairWithLootNear(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return "";
    const LootEntry* best = nullptr;
    double bestDist = a_radius;
    for (const auto& l : rt.Sim().loot()) {
        if (l.lair == kInvalidNode) continue;
        const double d = distance(l.pos, {a_x, a_y});
        if (d <= bestDist) {
            bestDist = d;
            best = &l;
        }
    }
    return best ? rt.Graph().node(best->lair).id.c_str() : "";
}

std::vector<std::int32_t> TakeLootItemIDs(std::monostate, RE::BSFixedString a_lair) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    rt.LastLoot().clear();
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    const NodeIndex n = rt.Graph().find(a_lair.c_str());
    if (n == kInvalidNode) return out;
    rt.LastLoot() = rt.Sim().takeLoot(n);
    for (const auto& s : rt.LastLoot().stacks()) out.push_back(static_cast<std::int32_t>(s.item));
    return out;
}

// Cargo creatures left on the road: where the nearest heap lies within radius ([x, y]),
// empty if none.
std::vector<float> RoadLootNear(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto at = rt.Sim().roadLootNear({a_x, a_y}, a_radius);
    return at ? std::vector<float>{static_cast<float>(at->x), static_cast<float>(at->y)} : std::vector<float>{};
}

// Takes that heap from the ledger (counts: LastLootCounts) for the bag the game puts there.
std::vector<std::int32_t> TakeRoadLootIDs(std::monostate, float a_x, float a_y, float a_radius) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    rt.LastLoot().clear();
    std::vector<std::int32_t> out;
    if (!rt.Loaded()) return out;
    rt.LastLoot() = rt.Sim().takeRoadLoot({a_x, a_y}, a_radius);
    for (const auto& s : rt.LastLoot().stacks()) out.push_back(static_cast<std::int32_t>(s.item));
    return out;
}

std::vector<std::int32_t> LastLootCounts(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::int32_t> out;
    for (const auto& s : rt.LastLoot().stacks()) out.push_back(static_cast<std::int32_t>(s.count));
    return out;
}

// ------------------------------------------------------------- terminal

RE::BSFixedString ThreatReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    // 6 roads (2 lines each): the message box must fit on the screen.
    return rt.Loaded() ? Shown("threat", threatReport(rt.Sim(), rt.Graph(), 6)) : "Uplink dead. Blame the Pentagon.";
}

RE::BSFixedString ConvoyReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? Shown("convoys", convoyReport(rt.Sim(), rt.Graph())) : "Uplink dead. Blame the Pentagon.";
}

RE::BSFixedString StatsReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? Shown("stats", statsReport(rt.Sim())) : "Uplink dead. Blame the Pentagon.";
}

RE::BSFixedString ChokepointReport(std::monostate) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    return rt.Loaded() ? Shown("checkpoints", chokepointReport(rt.Sim(), rt.Graph())) : "Uplink dead. Blame the Pentagon.";
}

}  // namespace

bool RegisterPapyrus(RE::BSScript::IVirtualMachine* a_vm) {
    if (!a_vm) return false;
#define BIND(name) a_vm->BindNativeMethod(kScript, #name, name, true)
    BIND(Initialize);
    BIND(ReloadData);
    BIND(Advance);
    BIND(Dispatch);
    BIND(CancelConvoy);
    BIND(PlayerEngaged);
    BIND(ResolveByPlayer);
    BIND(SetSOSDistance);
    BIND(AddCheckpoint);
    BIND(CheckpointSites);
    BIND(SiteTier);
    BIND(TierName);
    BIND(TierTroops);
    BIND(TierComponents);
    BIND(TierScraps);
    BIND(TierCounts);
    BIND(TierCount);
    BIND(RoadsideSite);
    BIND(SitesNear);
    BIND(SiteInfo);
    BIND(SiteName);
    BIND(SiteOwner);
    BIND(SitePieces);
    BIND(SiteLocationNear);
    BIND(AddCaptives);
    BIND(CaptivesIn);
    BIND(CheckpointBuildHours);
    BIND(DispatchBuild);
    BIND(BuildRefusal);
    BIND(NearestCheckpoint);
    BIND(SendOrder);
    BIND(StartMarch);
    BIND(MarchHoursLeft);
    BIND(EventMarch);
    BIND(MarchIds);
    BIND(ConvoyPosition);
    BIND(MarchLine);
    BIND(ConvoyDestination);
    BIND(MarchTarget);
    BIND(MarchKind);
    BIND(LairFoundRespawned);
    BIND(ReinforceBattle);
    BIND(Battle3DMax);
    BIND(DailyReportText);
    BIND(RosterReportText);
    BIND(ArmyNumbers);
    BIND(LastSalvage);
    BIND(SendSpy);
    BIND(SpyChanceNow);
    BIND(SpyMissionName);
    BIND(SpyZonesNow);
    BIND(SetFrontStance);
    BIND(FrontStanceNow);
    BIND(SetAutoGarrison);
    BIND(AutoGarrisonOn);
    BIND(SetQuartermaster);
    BIND(QuartermasterOn);
    BIND(NextSupplyRuns);
    BIND(SupplyRunInfo);
    BIND(ArsenalNode);
    BIND(ReliefOnWay);
    BIND(EventOurs);
    BIND(SoldiersInBattle);
    BIND(RearCampSites);
    BIND(GarrisonPlaces);
    BIND(GarrisonSectorCount);
    BIND(SettlementGarrison);
    BIND(HeldZoneNear);
    BIND(ZoneGarrison);
    BIND(EventNote);
    BIND(BattlePlanInfo);
    BIND(BattleNote);
    BIND(ModGateCount);
    BIND(ModGateFile);
    BIND(ModGateID);
    BIND(SetModGate);
    BIND(ConvoyTroops);
    BIND(BattleState);
    BIND(BattleFactionOf);
    BIND(TakeBattle3D);
    BIND(ResolveBattle3D);
    BIND(CheckpointFaction);
    BIND(PostClearedByPlayer);
    BIND(ScuttleCheckpoint);
    BIND(AddEnemyPost);
    BIND(WarTight);
    BIND(FactionStandingOf);
    BIND(EnemyFled);
    BIND(ConvoyMorale);
    BIND(FactionHome);
    BIND(OwnCheckpoints);
    BIND(BattleSpots);
    BIND(CheckpointStage);
    BIND(CheckpointTroopsAt);
    BIND(CheckpointTierAt);
    BIND(NodeHeading);
    BIND(SetPieceForms);
    BIND(SetPieceOffsets);
    BIND(CheckpointSetRanges);
    BIND(CheckpointSoldier);
    BIND(SiteDanger);
    BIND(CheckpointSuppliers);
    BIND(SetAutoCheckpoints);
    BIND(AutoCheckpoints);
    BIND(AutoCheckpointCount);
    BIND(NextAutoCheckpoints);
    BIND(NodePosition);
    BIND(RemoveCheckpoint);
    BIND(SetZoneModifier);
    BIND(EventCount);
    BIND(ClearEvents);
    a_vm->BindNativeMethod(kScript, "EventType", EventType_, true);
    BIND(EventCaravan);
    BIND(EventPosition);
    BIND(EventNodeId);
    BIND(EventFaction);
    BIND(EventMessage);
    BIND(EventItemIDs);
    BIND(EventCounts);
    BIND(NodeForm);
    BIND(NodeFormFile);
    BIND(NodeFormID);
    BIND(NearestNodeId);
    BIND(NearestSettlementId);
    BIND(DestinationCount);
    BIND(DestinationAt);
    BIND(NodeLocationFile);
    BIND(NodeLocationID);
    BIND(ZoneLocationFile);
    BIND(ZoneLocationID);
    BIND(NodeName);
    BIND(SetAliasText);
    BIND(OrderAssault);
    BIND(OrderRaid);
    BIND(SpoilingAttack);
    BIND(SetDefensePlan);
    BIND(OrderPlan);
    BIND(OrderRetreat);
    BIND(SetPlayerPresent);
    BIND(SetFieldCommander);
    BIND(CommanderWounded);
    BIND(SetOwnedSettlements);
    BIND(PlanName);
    BIND(BattleReport);
    BIND(LatestBattle);
    BIND(NearestZone);
    BIND(AddTroops);
    BIND(NoteDiagnostic);
    BIND(EventBattle);
    BIND(EventBattleKind);
    BIND(EventOutcome);
    BIND(EventRound);
    BIND(EventBattleNumbers);
    BIND(GearPower);
    BIND(EscortPower);
    BIND(EscortMorale);
    BIND(SetSynthProduction);
    BIND(Synths);
    BIND(SetFactionStanding);
    BIND(SetArtillery);
    BIND(RecruitBonus);
    BIND(LairCleared);
    BIND(LairRespawned);
    BIND(LairHeld);
    BIND(LairEmptied);
    BIND(VacantRetaken);
    BIND(VacantLairs);
    BIND(ZoneEmptied);
    BIND(ZoneRetaken);
    BIND(ZoneClearMethod);
    BIND(ZoneVacant);
    BIND(AreaZoneNear);
    BIND(VacantZones);
    BIND(PlayerSpot);
    BIND(GroupDead);
    BIND(GroupAlive);
    BIND(Battle3DLosses);
    BIND(MenKilled);
    BIND(GoInNow);
    BIND(MenuKey);
    BIND(HudColor);
    BIND(MapData);
    BIND(MapInfo);
    BIND(MapAction);
    BIND(MapSummary);
    BIND(MapProvinces);
    BIND(MapSites);
    BIND(MapLines);
    BIND(BreakOut);
    BIND(MapDanger);
    BIND(SettlementBattle);
    BIND(SetSitesGone);
    BIND(SetNativeGone);
    BIND(FootholdCount);
    BIND(FootholdEnableIds);
    BIND(FootholdPlugin);
    BIND(FootholdOpposite);
    BIND(SetFootholdsActive);
    BIND(SiteCount);
    BIND(SiteMarkerIds);
    BIND(SetSitesSeen);
    BIND(SiteLocationIds);
    BIND(SetSitesCleared);
    BIND(TargetNames);
    BIND(PlanNames);
    BIND(PerfStart);
    BIND(PerfMark);
    BIND(PerfEnd);
    BIND(SetFactionPeaceful);
    BIND(ZoneCount);
    BIND(ZoneId);
    BIND(FindZone);
    BIND(ZoneLair);
    BIND(ZoneName);
    BIND(ZoneUnderAttack);
    BIND(WithdrawZone);
    BIND(DefendZone);
    BIND(ResolveZoneBattle);
    BIND(SetRecruitment);
    BIND(Manpower);
    BIND(AssignGarrison);
    BIND(WarReport);
    BIND(EventZone);
    BIND(EventFlag);
    BIND(EventHoldHours);
    BIND(EventWinChance);
    BIND(LairCount);
    BIND(LairAt);
    BIND(SettlementOccupied);
    BIND(SettlementUnderAttack);
    BIND(OccupiedCount);
    BIND(SettlementEnemy);
    BIND(Occupiers);
    BIND(SetSettlementDefense);
    BIND(SetSettlementHappiness);
    BIND(SettlementUprising);
    BIND(SettlementUprisingUnderWay);
    BIND(OrderTargets);
    BIND(ForecastOrder);
    BIND(EffectiveOrderPlan);
    BIND(SetArtilleryShells);
    BIND(ArtilleryNodeId);
    BIND(GunsLine);
    BIND(OrderPlans);
    BIND(OrderProblem);
    BIND(PlanBlurb);
    BIND(BattleIds);
    BIND(BattlePlace);
    BIND(BattleZone);
    BIND(BattleLine);
    BIND(ZonePosition);
    BIND(BattlePosition);
    a_vm->BindNativeMethod(kScript, "LocationMarker", LocationMarker, false);  // main thread
    BIND(AssignSettlementGarrison);
    BIND(AttackSettlement);
    BIND(WithdrawSettlement);
    BIND(OrderLiberation);
    BIND(DamageOccupiers);
    BIND(PlayerDefendsSettlement);
    BIND(ResolveSettlementBattle);
    BIND(DamageAttackers);
    BIND(SettlementAttackers);
    a_vm->BindNativeMethod(kScript, "MarkOccupied", MarkOccupied, false);  // main thread
    BIND(LairNeedsSweep);
    BIND(LairSwept);
    BIND(SweepPendingCount);
    BIND(RequestSweep);
    BIND(LocationWithin);
    // Walks the process lists: must run on the main thread, not a VM tasklet.
    a_vm->BindNativeMethod(kScript, "SweepTargets", SweepTargets, false);
    a_vm->BindNativeMethod(kScript, "SweepTargetsNear", SweepTargetsNear, false);
    BIND(SweepZones);
    BIND(ZoneSwept);
    BIND(ZoneArea);
    BIND(ZoneFaction);
    a_vm->BindNativeMethod(kScript, "AlliesNear", AlliesNear, false);
    a_vm->BindNativeMethod(kScript, "PlanCheckpointSet", PlanCheckpointSet, false);
    BIND(NoteMod);
    BIND(LairWithLootNear);
    BIND(RoadLootNear);
    BIND(TakeRoadLootIDs);
    BIND(TakeLootItemIDs);
    BIND(LastLootCounts);
    BIND(ThreatReport);
    BIND(ConvoyReport);
    BIND(StatsReport);
    BIND(ChokepointReport);
#undef BIND
    Log("Papyrus natives registered");
    // Addictol is an F4SE DLL, not a plugin: Game.IsPluginInstalled cannot see it.
    if (REX::W32::GetModuleHandleW(L"Addictol.dll")) Log("Compatibility: found Addictol.dll");
    return true;
}

}  // namespace dplc::plugin

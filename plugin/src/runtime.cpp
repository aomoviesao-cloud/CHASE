#include "runtime.hpp"
#include "place_knowledge.hpp"

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>

#include "dplc/config.hpp"
#include "dplc/serializer.hpp"

#include "F4SE/F4SE.h"
#include "REX/W32/OLE32.h"
#include "REX/W32/SHELL32.h"

namespace dplc::plugin {

namespace {

std::filesystem::path DataDir() { return std::filesystem::path("Data") / "DPLC"; }

bool ReadFile(const std::filesystem::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

void LogReport(const char* file, const ConfigReport& rep) {
    for (const auto& e : rep.errors) Log(std::string("[config error] ") + e);
    for (const auto& w : rep.warnings) Log(std::string("[config warning] ") + w);
    if (rep.ok() && rep.warnings.empty()) Log(std::string(file) + " loaded cleanly");
}

void ParseClutterRefs(const std::string& text, std::unordered_set<std::uint32_t>& out, const char* a_key = "\"refs\"") {
    const auto key = text.find(a_key);
    if (key == std::string::npos) return;
    const auto open = text.find('[', key + 6);
    if (open == std::string::npos) return;
    const auto close = text.find(']', open + 1);
    if (close == std::string::npos) return;
    std::size_t i = open + 1;
    while (i < close) {
        const auto q1 = text.find('"', i);
        if (q1 == std::string::npos || q1 >= close) break;
        const auto q2 = text.find('"', q1 + 1);
        if (q2 == std::string::npos || q2 >= close) break;
        std::string tok = text.substr(q1 + 1, q2 - q1 - 1);
        const char* s = tok.c_str();
        if (tok.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
        char* end = nullptr;
        const unsigned long val = std::strtoul(s, &end, 16);
        if (end && end != s && *end == '\0' && val != 0) {
            out.insert(static_cast<std::uint32_t>(val));
        }
        i = q2 + 1;
    }
}

}  // namespace

// Documents/My Games/<save folder>/F4SE, the folder F4SE itself logs to.
std::optional<std::filesystem::path> LogDirectory() {
    const auto saveFolder = F4SE::GetSaveFolderName();
    if (saveFolder.empty()) return std::nullopt;
    wchar_t* buffer = nullptr;
    const auto result = REX::W32::SHGetKnownFolderPath(REX::W32::FOLDERID_Documents,
                                                       REX::W32::KF_FLAG_DEFAULT, nullptr, &buffer);
    std::unique_ptr<wchar_t[], decltype(&REX::W32::CoTaskMemFree)> known(buffer, REX::W32::CoTaskMemFree);
    if (!known || result != 0) return std::nullopt;
    return std::filesystem::path(known.get()) / "My Games" / saveFolder / "F4SE";
}

// The last runs are kept (DPLC-1.log is the run before
// this one, then DPLC-2.log, DPLC-3.log), so a log is not lost when the game is
// started again before anyone read it.
void Log(const std::string& msg) {
    static std::mutex mutex;
    std::scoped_lock lock(mutex);
    static bool initialized = false;
    static std::ofstream file;
    if (!initialized) {
        initialized = true;
        if (auto dir = LogDirectory()) {
            std::error_code ec;
            std::filesystem::create_directories(*dir, ec);
            const auto old = [&](int n) { return *dir / ("DPLC-" + std::to_string(n) + ".log"); };
            std::filesystem::remove(old(3), ec);
            std::filesystem::rename(old(2), old(3), ec);
            std::filesystem::rename(old(1), old(2), ec);
            std::filesystem::rename(*dir / "DPLC.log", old(1), ec);
            file.open(*dir / "DPLC.log", std::ios::trunc);
            if (file) {
                const std::time_t now = std::time(nullptr);
                char stamp[32] = {};
                std::tm local{};
                if (localtime_s(&local, &now) == 0) std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M", &local);
                file << "DPLC log, game started " << stamp << '\n';
            }
        }
    }
    if (file) {
        file << msg << '\n';
        file.flush();
    }
}

Runtime& Runtime::Get() {
    static Runtime instance;
    return instance;
}

void Runtime::SetCacheClearCallback(CacheClearFn fn) {
    cacheClearFn_.store(fn, std::memory_order_release);
}

void Runtime::ClearTransientCaches() {
    pending_.clear();
    lastLoot_.clear();
    if (const auto fn = cacheClearFn_.load(std::memory_order_acquire)) {
        fn();
    }
}

bool Runtime::LoadData() {
    try {
        RoadGraph graph;
        Balance balance;
        std::vector<InfluenceZone> zones;

        std::string text;
        ConfigReport roadsRep, zonesRep, balanceRep;
        if (!ReadFile(DataDir() / "roads.json", text) || !loadRoads(text, graph, roadsRep)) {
            LogReport("roads.json", roadsRep);
            Log("roads.json missing or unreadable; DPLC stays inactive");
            return false;
        }
        LogReport("roads.json", roadsRep);

        if (ReadFile(DataDir() / "zones.json", text)) {
            loadZones(text, zones, zonesRep);
            LogReport("zones.json", zonesRep);
        }
        std::vector<Site> sites;
        if (ReadFile(DataDir() / "sites.json", text)) {
            ConfigReport sitesRep;
            loadSites(text, sites, sitesRep);
            LogReport("sites.json", sitesRep);
        } else {
            Log("sites.json missing: places do not develop");
        }
        std::vector<GuestBase> guests;  // people another mod moves into places, and its own places
        if (ReadFile(DataDir() / "guest_bases.json", text)) {
            ConfigReport guestRep;
            loadSites(text, sites, guestRep);
            loadGuestBases(text, guests, guestRep);
            LogReport("guest_bases.json", guestRep);
        }
        LoadPlaceMentions(ReadFile(DataDir() / "place_mentions.json", text) ? text : std::string{});
        if (ReadFile(DataDir() / "road_paths.json", text)) {
            ConfigReport pathsRep;
            std::vector<RoadPath> roadPaths;
            if (loadRoadPaths(text, roadPaths, pathsRep))
                for (const auto& path : roadPaths) graph.setPath(path);
            LogReport("road_paths.json", pathsRep);
        }
        if (ReadFile(DataDir() / "walk_routes.json", text)) {
            ConfigReport walkReport;
            if (loadWalkRoutes(text, graph, walkReport)) LogReport("walk_routes.json", walkReport);
            else Log("walk_routes.json rejected: using map traces");
        }
        std::vector<Foothold> footholds;  // camps another mod gives the Minutemen (You and What Army 2)
        if (ReadFile(DataDir() / "footholds.json", text)) {
            ConfigReport campsRep;
            loadFootholds(text, footholds, campsRep);
            LogReport("footholds.json", campsRep);
        }
        std::vector<WildPoint> wild;  // creatures with no place of their kind near
        if (ReadFile(DataDir() / "wild.json", text)) {
            ConfigReport wildRep;
            loadWild(text, wild, wildRep);
            LogReport("wild.json", wildRep);
        }
        if (ReadFile(DataDir() / "balance.json", text)) {
            loadBalance(text, balance, balanceRep);
            LogReport("balance.json", balanceRep);
        }
        if (ReadFile(DataDir() / "names.json", text)) {
            ConfigReport namesRep;
            loadNames(text, balance, namesRep);
            LogReport("names.json", namesRep);
        } else {
            Log("names.json missing: named soldiers are numbered");
        }

        std::vector<std::uint32_t> roadPiecesList;
        if (ReadFile(DataDir() / "road_pieces.json", text)) {
            ConfigReport piecesRep;
            loadRoadPieces(text, roadPiecesList, piecesRep);
            LogReport("road_pieces.json", piecesRep);
        } else {
            Log("road_pieces.json missing: checkpoint sets cannot find the road");
        }
        std::unordered_set<std::uint32_t> roadPieces(roadPiecesList.begin(), roadPiecesList.end());

        std::unordered_set<std::uint32_t> safeClutter, keepClutter;
        if (ReadFile(DataDir() / "clutter.json", text)) {
            ParseClutterRefs(text, safeClutter);
            ParseClutterRefs(text, keepClutter, "\"keep\"");
            Log("Clutter: " + std::to_string(safeClutter.size()) + " precombine-safe refs loaded, " +
                std::to_string(keepClutter.size()) + " camp-building pieces always kept");
        } else {
            Log("clutter.json missing: enemy camp clutter stays untouched");
        }

        std::unordered_map<std::string, SiteRefs> siteRefs;
        if (ReadFile(DataDir() / "site_refs.json", text)) {
            ConfigReport refsRep;
            loadSiteRefs(text, siteRefs, refsRep);
            LogReport("site_refs.json", refsRep);
        } else {
            Log("site_refs.json missing: checkpoint sets see only loaded references");
        }

        GroundMap ground;
        if (ReadFile(DataDir() / "ground.json", text)) {
            ConfigReport groundRep;
            loadGround(text, ground, groundRep);
            LogReport("ground.json", groundRep);
            int pads = 0;
            for (const auto& g : ground.grids) pads += g.hasPad ? 1 : 0;
            Log("Ground: " + std::to_string(ground.grids.size()) + " grids, " + std::to_string(ground.floors.size()) +
                " floors, " + std::to_string(pads) + " pads");
        } else {
            Log("ground.json missing: sets and men placed from map marker heights");
        }
        if (ReadFile(DataDir() / "world.bin", text)) {
            auto world = std::make_shared<WorldMap>();
            ConfigReport worldRep;
            if (loadWorld(text, *world, worldRep)) {
                Log("World: " + std::to_string(world->cellCount()) + " cells, " +
                    std::to_string(world->floorCount()) + " floors, " + std::to_string(world->obstacleCount()) +
                    " obstacles, " + std::to_string(world->roadCount()) + " road lines, " +
                    std::to_string(world->rooftopCount()) + " rooftops");
                ground.world = std::move(world);
            }
            LogReport("world.bin", worldRep);
            text.clear();
            text.shrink_to_fit();
        } else {
            Log("world.bin missing: the ground is known only round places and roads");
        }
        ground_ = std::move(ground);  // read only by the placing code; not part of the sim

        VignetteLibrary vignettes;
        if (ReadFile(DataDir() / "vignettes.json", text)) {
            ConfigReport vigRep;
            if (loadVignettes(text, vignettes, vigRep)) {
                Log("Vignettes: " + std::to_string(vignettes.vignettes.size()) + " loaded");
            }
            LogReport("vignettes.json", vigRep);
        }

        std::unordered_map<std::string, DoorAnchor> anchors;
        if (ReadFile(DataDir() / "anchors.json", text)) {
            ConfigReport ancRep;
            if (loadSiteAnchors(text, anchors, ancRep)) {
                Log("Anchors: " + std::to_string(anchors.size()) + " loaded");
            }
            LogReport("anchors.json", ancRep);
        }

        // placing data like the ground: read only by the placing code, not part of the sim
        {
            ChokeLibrary chokes;
            if (ReadFile(DataDir() / "chokes.json", text)) {
                ConfigReport rep;
                if (loadChokes(text, chokes, rep)) Log("Chokes: " + std::to_string(chokes.nodes.size()) + " nodes");
                LogReport("chokes.json", rep);
            } else {
                Log("chokes.json missing: checkpoints are laid without the navmesh's cuts");
            }
            chokes_ = std::move(chokes);
            StyleLibrary style;
            if (ReadFile(DataDir() / "style.json", text)) {
                ConfigReport rep;
                if (loadStyle(text, style, rep)) Log("Barrier style: " + std::to_string(style.families.size()) + " families");
                LogReport("style.json", rep);
            }
            style_ = std::move(style);
            SiteFeatures features;
            if (ReadFile(DataDir() / "features.json", text)) {
                ConfigReport rep;
                if (loadFeatures(text, features, rep))
                    Log("Site features: " + std::to_string(features.walls.size()) + " walls, " +
                        std::to_string(features.streets.size()) + " street pieces, " + std::to_string(features.decks.size()) +
                        " deck patches, " + std::to_string(features.templates.size()) + " board patterns");
                LogReport("features.json", rep);
            }
            ground_.setDecks(features.decks);  // a wreck's deck is ground to stand on
            features_ = std::move(features);
            CampStyle campStyle;
            if (ReadFile(DataDir() / "camp_style.json", text)) {
                ConfigReport rep;
                if (loadCampStyle(text, campStyle, rep))
                    Log("Camp style: from " + std::to_string(campStyle.samples) + " of Bethesda's beds and fires");
                LogReport("camp_style.json", rep);
            }
            campStyle_ = campStyle;
            PlaceLoreLibrary placeLore;
            if (ReadFile(DataDir() / "place_lore.json", text)) {
                ConfigReport rep;
                if (loadPlaceLore(text, placeLore, rep))
                    Log("Place lore: " + std::to_string(placeLore.places.size()) +
                        " places (the game's tags, where their people slept, their things)");
                LogReport("place_lore.json", rep);
            }
            placeLore_ = std::move(placeLore);
        }

        std::vector<FlagSwapEntry> flags;
        if (ReadFile(DataDir() / "flags.json", text)) {
            ConfigReport flagsRep;
            if (loadFlags(text, flags, flagsRep)) {
                Log("Flags: " + std::to_string(flags.size()) + " loaded");
            }
            LogReport("flags.json", flagsRep);
        }
        // restore.json: what a place held a while gets back (lit street lamps, cleaned paintings, a
        // flag by a statue), placed and taken away like the flags
        std::vector<std::pair<std::string, std::string>> restoreRemaps;
        if (ReadFile(DataDir() / "restore.json", text)) {
            ConfigReport restoreRep;
            std::vector<FlagSwapEntry> restored;
            if (loadFlags(text, restored, restoreRep)) {
                Log("Restore: " + std::to_string(restored.size()) + " things for places held a while");
                flags.insert(flags.end(), restored.begin(), restored.end());
            }
            if (loadRestoreRemaps(text, restoreRemaps, restoreRep))
                Log("Restore: " + std::to_string(restoreRemaps.size()) + " cleaned materials");
            LogReport("restore.json", restoreRep);
        }

        std::vector<InteriorCampAnchor> interiorAnchors;
        if (ReadFile(DataDir() / "interior_anchors.json", text)) {
            ConfigReport intRep;
            if (loadInteriorAnchors(text, interiorAnchors, intRep)) {
                Log("Interior anchors: " + std::to_string(interiorAnchors.size()) + " loaded");
            }
            LogReport("interior_anchors.json", intRep);
        }
        // interiors.json: doors and rooms for the Places page's 3D view (not the sim's)
        if (ReadFile(DataDir() / "interiors.json", text)) {
            ConfigReport inRep;
            std::unordered_map<std::string, SiteInteriors> interiors;
            if (loadInteriors(text, interiors, inRep)) {
                Log("Interiors: " + std::to_string(interiors.size()) + " places with rooms");
                interiors_ = std::move(interiors);
            }
            LogReport("interiors.json", inRep);
        }

        // Preserve the running state across a data reload by round-tripping a save.
        std::vector<std::uint8_t> snapshot;
        if (sim_) Save(snapshot);

        // Save prior state so any construction/restore failure rolls back cleanly without dangling refs.
        auto oldGraph = std::move(graph_);
        auto oldBalance = std::move(balance_);
        auto oldZones = std::move(zones_);
        auto oldRoadPieces = std::move(roadPieces_);
        auto oldSafeClutter = std::move(safeClutter_);
        auto oldKeepClutter = std::move(keepClutter_);
        auto oldSiteRefs = std::move(siteRefs_);
        auto oldVignettes = std::move(vignettes_);
        auto oldAnchors = std::move(anchors_);
        auto oldFlags = std::move(flags_);
        auto oldRestoreRemaps = std::move(restoreRemaps_);
        auto oldInteriorAnchors = std::move(interiorAnchors_);
        const bool oldShapesPopulated = shapesPopulated_;
        auto oldSim = std::move(sim_);
        auto oldPending = std::move(pending_);
        auto oldLastLoot = std::move(lastLoot_);
        try {
            graph_ = std::move(graph);
            balance_ = std::move(balance);
            zones_ = std::move(zones);
            roadPieces_ = std::move(roadPieces);
            safeClutter_ = std::move(safeClutter);
            keepClutter_ = std::move(keepClutter);
            siteRefs_ = std::move(siteRefs);
            vignettes_ = std::move(vignettes);
            anchors_ = std::move(anchors);
            flags_ = std::move(flags);
            restoreRemaps_ = std::move(restoreRemaps);
            interiorAnchors_ = std::move(interiorAnchors);
            shapesPopulated_ = false;
            const auto seed = static_cast<std::uint64_t>(
                std::chrono::steady_clock::now().time_since_epoch().count());
            sim_ = std::make_unique<LogisticsSim>(graph_, balance_, seed);
            sim_->threat().zones() = zones_;
            sim_->sites() = std::move(sites);
            sim_->footholds() = std::move(footholds);  // on as the game says (Papyrus ScanFootholds)
            sim_->guestBases() = std::move(guests);
            sim_->wild() = std::move(wild);
            sim_->updateZoneActivity();  // quest-faction zones start inactive
            sim_->threat().rebuild();
            // restore.json: how many things of each kind each place has, and each one's turn
            // (its place in the crew's work: the n-th of its kind at its site)
            {
                std::map<std::string, std::array<int, RestoreKindCount>> totals;
                for (auto& f : flags_) {
                    if (f.restoreKind < 0 || f.restoreKind >= RestoreKindCount || f.siteId.empty()) continue;
                    auto& t = totals[f.siteId];
                    f.restoreOrdinal = t[static_cast<std::size_t>(f.restoreKind)]++;
                }
                for (const auto& [site, t] : totals)
                    for (int k = 0; k < RestoreKindCount; ++k)
                        if (t[static_cast<std::size_t>(k)] > 0) sim_->setRestoreTotals(site, k, t[static_cast<std::size_t>(k)]);
                Log("Restore: " + std::to_string(totals.size()) + " places to put back together");
            }
            if (!snapshot.empty()) {
                if (!Load(snapshot)) {
                    Log("LoadData: failed to restore simulation snapshot after reload; starting fresh");
                }
            } else {
                ClearTransientCaches();
            }
        } catch (...) {
            sim_.reset();
            graph_ = std::move(oldGraph);
            balance_ = std::move(oldBalance);
            zones_ = std::move(oldZones);
            roadPieces_ = std::move(oldRoadPieces);
            safeClutter_ = std::move(oldSafeClutter);
            keepClutter_ = std::move(oldKeepClutter);
            siteRefs_ = std::move(oldSiteRefs);
            vignettes_ = std::move(oldVignettes);
            anchors_ = std::move(oldAnchors);
            flags_ = std::move(oldFlags);
            restoreRemaps_ = std::move(oldRestoreRemaps);
            interiorAnchors_ = std::move(oldInteriorAnchors);
            shapesPopulated_ = oldShapesPopulated;
            sim_ = std::move(oldSim);
            pending_ = std::move(oldPending);
            lastLoot_ = std::move(oldLastLoot);
            throw;
        }

        Log("DPLC network: " + std::to_string(graph_.nodeCount()) + " nodes, " +
            std::to_string(graph_.edgeCount()) + " roads, " + std::to_string(zones_.size()) + " zones, " +
            std::to_string(sim_->sites().size()) + " sites");
        return true;
    } catch (const std::exception& e) {
        Log(std::string("LoadData failed with exception: ") + e.what());
        return false;
    } catch (...) {
        Log("Unknown exception in LoadData");
        return false;
    }
}

void Runtime::AdvanceToGameDays(double gameDays) {
    if (!sim_) return;
    // The sim's clock is the game clock in hours and lives in the co-save, so time
    // passed since loading a save (e.g. sleeping before the first tick) is not lost.
    if (sim_->advanceTo(gameDays * 24.0) > 0.0) {
        const auto& zones = sim_->threat().zones();
        auto zoneLabel = [&](int zi) -> std::string {
            if (zi >= 0 && static_cast<std::size_t>(zi) < zones.size())
                return zones[static_cast<std::size_t>(zi)].id;
            return {};
        };
        auto nodeLabel = [&](NodeIndex n) -> std::string {
            if (n != kInvalidNode && n < graph_.nodeCount())
                return graph_.node(n).id;
            return {};
        };
        for (auto& e : sim_->drainEvents()) {
            switch (e.type) {
                case EventType::ZoneTaken:
                case EventType::ZoneLost:
                case EventType::ZoneReinfested:
                    if (const auto id = zoneLabel(e.zone); !id.empty()) {
                        const char* prefix = e.type == EventType::ZoneTaken ? "Sector taken: "
                                           : e.type == EventType::ZoneLost  ? "Sector lost: "
                                                                            : "Sector reinfested: ";
                        Log(prefix + id);
                    }
                    break;
                case EventType::SettlementOccupied:
                case EventType::SettlementLiberated:
                    if (const auto id = nodeLabel(e.node); !id.empty()) {
                        Log(std::string(e.type == EventType::SettlementOccupied ? "Settlement occupied: "
                                                                                : "Settlement liberated: ") +
                            id);
                    }
                    break;
                case EventType::CheckpointBuilding:
                case EventType::CheckpointBuilt:
                case EventType::CheckpointCaptured:
                case EventType::CheckpointLost:
                case EventType::CheckpointScuttled:
                    if (const auto id = nodeLabel(e.node); !id.empty()) {
                        const char* prefix = e.type == EventType::CheckpointBuilding ? "Checkpoint building: "
                                           : e.type == EventType::CheckpointBuilt    ? "Checkpoint ready: "
                                           : e.type == EventType::CheckpointCaptured ? "Checkpoint captured: "
                                           : e.type == EventType::CheckpointLost     ? "Checkpoint lost: "
                                                                                     : "Checkpoint scuttled: ";
                        Log(prefix + id);
                    }
                    break;
                case EventType::Raided:
                case EventType::Cancelled:
                    if (e.caravan != 0) {
                        Log(std::string(e.type == EventType::Raided ? "Convoy raided: #"
                                                                    : "Convoy cancelled: #") +
                            std::to_string(e.caravan));
                    }
                    break;
                case EventType::Encirclement:
                case EventType::SiteTaken:
                case EventType::SiteLost:
                    if (!e.note.empty()) Log(e.note);
                    break;
                default:
                    break;
            }
            pending_.push_back(std::move(e));
        }
    }
}

void Runtime::Save(std::vector<std::uint8_t>& out) {
    if (!sim_) return;
    ByteWriter w;
    sim_->save(w);
    out = w.data();
}

bool Runtime::Load(const std::vector<std::uint8_t>& in) {
    if (!sim_) return false;
    ClearTransientCaches();
    ByteReader r(in);
    sim_->threat().zones() = zones_;  // fresh modifiers, the save re-applies its own
    const bool ok = sim_->load(r);
    if (!ok) Log("Co-save record rejected (corrupt or from a newer version). Starting fresh.");
    for (auto& e : sim_->drainEvents()) pending_.push_back(std::move(e));
    return ok;
}

void Runtime::Revert() {
    ClearTransientCaches();
    if (sim_) {
        std::vector<std::uint8_t> none;  // loading nothing fails and leaves a clean, empty sim
        ByteReader r(none);
        sim_->threat().zones() = zones_;
        sim_->load(r);
    }
}

}  // namespace dplc::plugin

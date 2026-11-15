#include "runtime.hpp"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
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

// Documents/My Games/<save folder>/F4SE, the folder F4SE itself logs to.
std::optional<std::filesystem::path> LogDirectory() {
    wchar_t* buffer = nullptr;
    const auto result = REX::W32::SHGetKnownFolderPath(REX::W32::FOLDERID_Documents,
                                                       REX::W32::KF_FLAG_DEFAULT, nullptr, &buffer);
    std::unique_ptr<wchar_t[], decltype(&REX::W32::CoTaskMemFree)> known(buffer, REX::W32::CoTaskMemFree);
    if (!known || result != 0) return std::nullopt;
    return std::filesystem::path(known.get()) / "My Games" / F4SE::GetSaveFolderName() / "F4SE";
}

void LogReport(const char* file, const ConfigReport& rep) {
    for (const auto& e : rep.errors) Log(std::string("[config error] ") + e);
    for (const auto& w : rep.warnings) Log(std::string("[config warning] ") + w);
    if (rep.ok() && rep.warnings.empty()) Log(std::string(file) + " loaded cleanly");
}

}  // namespace

// The last runs are kept (DPLC-1.log is the run before
// this one, then DPLC-2.log, DPLC-3.log), so a log is not lost when the game is
// started again before anyone read it.
void Log(const std::string& msg) {
    static std::ofstream file = [] {
        std::ofstream f;
        if (auto dir = LogDirectory()) {
            std::error_code ec;
            const auto old = [&](int n) { return *dir / ("DPLC-" + std::to_string(n) + ".log"); };
            std::filesystem::remove(old(3), ec);
            std::filesystem::rename(old(2), old(3), ec);
            std::filesystem::rename(old(1), old(2), ec);
            std::filesystem::rename(*dir / "DPLC.log", old(1), ec);
            f.open(*dir / "DPLC.log", std::ios::trunc);
            const std::time_t now = std::time(nullptr);
            char stamp[32] = {};
            std::tm local{};
            if (localtime_s(&local, &now) == 0) std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M", &local);
            f << "DPLC log, game started " << stamp << '\n';
        }
        return f;
    }();
    if (file) {
        file << msg << '\n';
        file.flush();
    }
}

Runtime& Runtime::Get() {
    static Runtime instance;
    return instance;
}

bool Runtime::LoadData() {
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
    std::vector<RoadPath> roadPaths;  // the roads as they run on the map
    if (ReadFile(DataDir() / "road_paths.json", text)) {
        ConfigReport pathsRep;
        loadRoadPaths(text, roadPaths, pathsRep);
        LogReport("road_paths.json", pathsRep);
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

    std::vector<std::uint32_t> roadPieces;
    if (ReadFile(DataDir() / "road_pieces.json", text)) {
        ConfigReport piecesRep;
        loadRoadPieces(text, roadPieces, piecesRep);
        LogReport("road_pieces.json", piecesRep);
    } else {
        Log("road_pieces.json missing: checkpoint sets cannot find the road");
    }
    roadPieces_ = std::unordered_set<std::uint32_t>(roadPieces.begin(), roadPieces.end());
    siteRefs_.clear();
    if (ReadFile(DataDir() / "site_refs.json", text)) {
        ConfigReport sitesRep;
        loadSiteRefs(text, siteRefs_, sitesRep);
        LogReport("site_refs.json", sitesRep);
    } else {
        Log("site_refs.json missing: checkpoint sets see only loaded references");
    }

    // Preserve the running state across a data reload by round-tripping a save.
    std::vector<std::uint8_t> snapshot;
    if (sim_) Save(snapshot);

    graph_ = std::move(graph);
    balance_ = balance;
    zones_ = std::move(zones);
    const auto seed = static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    sim_ = std::make_unique<LogisticsSim>(graph_, balance_, seed);
    sim_->threat().zones() = zones_;
    sim_->sites() = std::move(sites);
    sim_->footholds() = std::move(footholds);  // on as the game says (Papyrus ScanFootholds)
    sim_->wild() = std::move(wild);
    sim_->setRoadPaths(std::move(roadPaths));
    sim_->updateZoneActivity();  // quest-faction zones start inactive
    sim_->threat().rebuild();
    if (!snapshot.empty()) Load(snapshot);

    Log("DPLC network: " + std::to_string(graph_.nodeCount()) + " nodes, " +
        std::to_string(graph_.edgeCount()) + " roads, " + std::to_string(zones_.size()) + " zones, " +
        std::to_string(sim_->sites().size()) + " sites");
    return true;
}

void Runtime::AdvanceToGameDays(double gameDays) {
    if (!sim_) return;
    // The sim's clock is the game clock in hours and lives in the co-save, so time
    // passed since loading a save (e.g. sleeping before the first tick) is not lost.
    if (sim_->advanceTo(gameDays * 24.0) > 0.0) {
        for (auto& e : sim_->drainEvents()) {
            if ((e.type == EventType::ZoneTaken || e.type == EventType::ZoneLost) && e.zone >= 0 &&
                static_cast<std::size_t>(e.zone) < sim_->threat().zones().size())
                Log(std::string(e.type == EventType::ZoneTaken ? "Sector taken: " : "Sector lost: ") +
                    sim_->threat().zones()[static_cast<std::size_t>(e.zone)].id);
            if ((e.type == EventType::CheckpointBuilding || e.type == EventType::CheckpointBuilt) && e.node < graph_.nodeCount())
                Log(std::string(e.type == EventType::CheckpointBuilding ? "Checkpoint building: " : "Checkpoint ready: ") +
                    graph_.node(e.node).id);
            if ((e.type == EventType::Raided || e.type == EventType::Cancelled) && e.caravan != 0)
                Log(std::string(e.type == EventType::Raided ? "Convoy raided: #" : "Convoy cancelled: #") +
                    std::to_string(e.caravan));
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
    ByteReader r(in);
    sim_->threat().zones() = zones_;  // fresh modifiers, the save re-applies its own
    const bool ok = sim_->load(r);
    if (!ok) Log("Co-save record rejected (corrupt or from a newer version). Starting fresh.");
    for (auto& e : sim_->drainEvents()) pending_.push_back(std::move(e));
    return ok;
}

void Runtime::Revert() {
    pending_.clear();
    lastLoot_.clear();
    if (sim_) {
        std::vector<std::uint8_t> none;  // loading nothing fails and leaves a clean, empty sim
        ByteReader r(none);
        sim_->threat().zones() = zones_;
        sim_->load(r);
    }
}

}  // namespace dplc::plugin

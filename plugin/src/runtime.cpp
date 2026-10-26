#include "runtime.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>

#include "dplc/config.hpp"
#include "dplc/serializer.hpp"

#include "F4SE/F4SE.h"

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

}  // namespace

void Log(const std::string& msg) {
    static std::ofstream file = [] {
        std::ofstream f;
        if (auto dir = F4SE::log::log_directory()) {
            f.open(*dir / "DPLC.log", std::ios::trunc);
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
    if (ReadFile(DataDir() / "balance.json", text)) {
        loadBalance(text, balance, balanceRep);
        LogReport("balance.json", balanceRep);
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
    sim_->threat().rebuild();
    if (!snapshot.empty()) Load(snapshot);

    Log("DPLC network: " + std::to_string(graph_.nodeCount()) + " nodes, " +
        std::to_string(graph_.edgeCount()) + " roads, " + std::to_string(zones_.size()) + " zones");
    return true;
}

void Runtime::AdvanceToGameDays(double gameDays) {
    if (!sim_) return;
    if (lastGameDays_ < 0.0) {
        // First tick after load: if this is a brand new sim, align its clock.
        if (sim_->now() <= 0.0) sim_->setNow(gameDays * 24.0);
        lastGameDays_ = gameDays;
        return;
    }
    const double deltaHours = (gameDays - lastGameDays_) * 24.0;
    lastGameDays_ = gameDays;
    if (deltaHours > 0.0) {
        sim_->advance(deltaHours);
        for (auto& e : sim_->drainEvents()) pending_.push_back(std::move(e));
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
    ResetClock();
    return ok;
}

void Runtime::Revert() {
    pending_.clear();
    lastLoot_.clear();
    ResetClock();
    if (sim_) {
        std::vector<std::uint8_t> none;  // loading nothing fails and leaves a clean, empty sim
        ByteReader r(none);
        sim_->threat().zones() = zones_;
        sim_->load(r);
    }
}

}  // namespace dplc::plugin

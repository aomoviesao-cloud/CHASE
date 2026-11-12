#pragma once
// Owns the single live simulation and everything the game layer needs around it.
// All access goes through Runtime::Get() under one mutex: Papyrus calls arrive on
// VM threads, save/load callbacks on the main thread.

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "dplc/balance.hpp"
#include "dplc/placement.hpp"
#include "dplc/road_graph.hpp"
#include "dplc/sim.hpp"

namespace dplc::plugin {

class Runtime {
public:
    static Runtime& Get();

    std::mutex& Mutex() { return mutex_; }

    // Loads Data/DPLC/*.json. Safe to call more than once; keeps the old network if
    // the new files are broken.
    bool LoadData();
    bool Loaded() const { return sim_ != nullptr; }

    RoadGraph& Graph() { return graph_; }
    Balance& BalanceData() { return balance_; }
    // Fallout4.esm road surface STATs (road_pieces.json), for the 3D checkpoint sets.
    bool IsRoadPiece(std::uint32_t formId) const { return roadPieces_.contains(formId); }
    // What Fallout4.esm has around a node (site_refs.json); nullptr if nothing known.
    const SiteRefs* SiteRefsOf(const std::string& node) const {
        const auto it = siteRefs_.find(node);
        return it == siteRefs_.end() ? nullptr : &it->second;
    }
    LogisticsSim& Sim() { return *sim_; }

    // Papyrus sends GameDaysPassed; the sim advances to that time.
    void AdvanceToGameDays(double gameDays);

    // Events drained from the sim and waiting for Papyrus to read them.
    std::vector<SimEvent>& Pending() { return pending_; }

    // Last result of TakeLoot, read by Papyrus in two calls (forms, then counts).
    Cargo& LastLoot() { return lastLoot_; }

    // Serialization (co-save).
    void Save(std::vector<std::uint8_t>& out);
    bool Load(const std::vector<std::uint8_t>& in);
    void Revert();

private:
    Runtime() = default;

    std::mutex mutex_;
    RoadGraph graph_;
    Balance balance_;
    std::vector<InfluenceZone> zones_;
    std::unordered_set<std::uint32_t> roadPieces_;
    std::unordered_map<std::string, SiteRefs> siteRefs_;
    std::unique_ptr<LogisticsSim> sim_;
    std::vector<SimEvent> pending_;
    Cargo lastLoot_;
};

void Log(const std::string& msg);

// Writes the faulting module/offset and a probable stack to DPLC.log on a crash.
void InstallCrashNote();

}  // namespace dplc::plugin

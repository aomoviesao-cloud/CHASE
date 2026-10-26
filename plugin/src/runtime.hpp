#pragma once
// Owns the single live simulation and everything the game layer needs around it.
// All access goes through Runtime::Get() under one mutex: Papyrus calls arrive on
// VM threads, save/load callbacks on the main thread.

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "dplc/balance.hpp"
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
    LogisticsSim& Sim() { return *sim_; }

    // Game clock bookkeeping: Papyrus sends GameDaysPassed, we advance by the delta.
    void AdvanceToGameDays(double gameDays);
    void ResetClock() { lastGameDays_ = -1.0; }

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
    std::unique_ptr<LogisticsSim> sim_;
    std::vector<SimEvent> pending_;
    Cargo lastLoot_;
    double lastGameDays_ = -1.0;
};

void Log(const std::string& msg);

}  // namespace dplc::plugin

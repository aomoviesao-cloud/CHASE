#pragma once
// Owns the single live simulation and everything the game layer needs around it.
// All access goes through Runtime::Get() under one mutex: Papyrus calls arrive on
// VM threads, save/load callbacks on the main thread.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "dplc/balance.hpp"
#include "dplc/camp.hpp"
#include "dplc/placement.hpp"
#include "dplc/post_search.hpp"
#include "dplc/road_graph.hpp"
#include "dplc/sim.hpp"

namespace dplc::plugin {

// The simulation's lock, timed: how long natives hold it (the DLL's own cost) is
// reported by the tick timer (PerfTickEnd). Used through std::scoped_lock as before.
class TimedMutex {
public:
    void lock() {
        mutex_.lock();
        since_ = std::chrono::steady_clock::now();
    }
    bool try_lock() {
        if (!mutex_.try_lock()) return false;
        since_ = std::chrono::steady_clock::now();
        return true;
    }
    void unlock() {
        heldNs_ += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                                  std::chrono::steady_clock::now() - since_).count());
        ++holds_;
        mutex_.unlock();
    }
    // Time held and how many times since the last call (read under the lock).
    void takeStats(std::uint64_t& a_ns, std::uint64_t& a_holds) {
        a_ns = heldNs_;
        a_holds = holds_;
        heldNs_ = 0;
        holds_ = 0;
    }

private:
    std::mutex mutex_;
    std::chrono::steady_clock::time_point since_{};
    std::uint64_t heldNs_ = 0;
    std::uint64_t holds_ = 0;
};

class Runtime {
public:
    static Runtime& Get();

    TimedMutex& Mutex() { return mutex_; }

    // Loads Data/DPLC/*.json. Safe to call more than once; keeps the old network if
    // the new files are broken.
    bool LoadData();
    bool Loaded() const { return sim_ != nullptr; }

    RoadGraph& Graph() { return graph_; }
    Balance& BalanceData() { return balance_; }
    // Fallout4.esm road surface STATs (road_pieces.json), for the 3D checkpoint sets.
    bool IsRoadPiece(std::uint32_t formId) const { return roadPieces_.contains(formId); }
    // Precombine-safe enemy faction clutter refs in Fallout4.esm (clutter.json).
    const std::unordered_set<std::uint32_t>& SafeClutter() const noexcept { return safeClutter_; }
    // Super mutant camp building pieces (scrap sheets, beams, brackets: they close roof holes) the
    // clutter sweep took away before 2026-12-06: put back, never taken again.
    const std::unordered_set<std::uint32_t>& KeepClutter() const noexcept { return keepClutter_; }
    // What Fallout4.esm has around a node (site_refs.json); nullptr if nothing known.
    // The real ground round nodes and places (ground.json); empty if missing.
    const GroundMap& Ground() const { return ground_; }
    const SiteRefs* SiteRefsOf(const std::string& node) const {
        const auto it = siteRefs_.find(node);
        return it == siteRefs_.end() ? nullptr : &it->second;
    }
    VignetteLibrary& Vignettes() { return vignettes_; }
    const VignetteLibrary& Vignettes() const { return vignettes_; }
    const DoorAnchor* AnchorOf(std::string_view id) const {
        if (id.empty() || anchors_.empty()) return nullptr;
        std::string low;
        low.reserve(id.size());
        for (char c : id) low.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
        const auto it = anchors_.find(low);
        return it == anchors_.end() ? nullptr : &it->second;
    }
    HeroLayoutLibrary& HeroLayouts() { return heroLayouts_; }
    const HeroLayoutLibrary& HeroLayouts() const { return heroLayouts_; }
    const HeroLayout* HeroLayoutOf(std::string_view id) const {
        return id.empty() ? nullptr : heroLayouts_.find(id);
    }
    // The navmesh's cuts round each node (chokes.json) and the game's barrier style
    // (style.json), for the checkpoint search; read only by the placing code.
    const ChokeLibrary& Chokes() const { return chokes_; }
    const StyleLibrary& Style() const { return style_; }
    // Walls with their material, streets, decks and Bethesda's board patches (features.json).
    const SiteFeatures& Features() const { return features_; }
    // How Bethesda pitched its own camps (camp_style.json): the camp's brief reads it.
    const CampStyle& CampStyleData() const { return campStyle_; }
    // What the game says of each place (place_lore.json): tags, where its people slept, things.
    const PlaceLoreLibrary& PlaceLoreData() const { return placeLore_; }
    const std::vector<FlagSwapEntry>& Flags() const { return flags_; }
    // restore.json's material remaps (painting materials -> our cleaned ones)
    const std::vector<std::pair<std::string, std::string>>& RestoreRemaps() const { return restoreRemaps_; }
    const std::vector<InteriorCampAnchor>& InteriorAnchors() const { return interiorAnchors_; }
    // interiors.json: a place's doors and rooms (nullptr: none)
    const SiteInteriors* Interiors(const std::string& site) const {
        const auto it = interiors_.find(site);
        return it == interiors_.end() ? nullptr : &it->second;
    }
    bool& PlacementShapesReady() { return shapesPopulated_; }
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

    using CacheClearFn = void (*)();
    void SetCacheClearCallback(CacheClearFn fn);

private:
    Runtime() = default;
    void ClearTransientCaches();

    TimedMutex mutex_;
    RoadGraph graph_;
    Balance balance_;
    std::vector<InfluenceZone> zones_;
    std::unordered_set<std::uint32_t> roadPieces_;
    std::unordered_set<std::uint32_t> safeClutter_;
    std::unordered_set<std::uint32_t> keepClutter_;
    std::unordered_map<std::string, SiteRefs> siteRefs_;
    GroundMap ground_;
    VignetteLibrary vignettes_;
    std::unordered_map<std::string, DoorAnchor> anchors_;
    HeroLayoutLibrary heroLayouts_;
    ChokeLibrary chokes_;
    StyleLibrary style_;
    SiteFeatures features_;
    CampStyle campStyle_;
    PlaceLoreLibrary placeLore_;
    std::vector<FlagSwapEntry> flags_;
    std::vector<std::pair<std::string, std::string>> restoreRemaps_;
    std::vector<InteriorCampAnchor> interiorAnchors_;
    std::unordered_map<std::string, SiteInteriors> interiors_;
    bool shapesPopulated_ = false;
    std::unique_ptr<LogisticsSim> sim_;
    std::vector<SimEvent> pending_;
    Cargo lastLoot_;
    std::atomic<CacheClearFn> cacheClearFn_{nullptr};
};

void Log(const std::string& msg);
std::optional<std::filesystem::path> LogDirectory();

// Writes the faulting module/offset and a probable stack to DPLC.log on a crash.
void InstallCrashNote();
void RefreshCrashModules();

}  // namespace dplc::plugin

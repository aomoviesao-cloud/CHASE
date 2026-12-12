#pragma once
// Text reports for the C.H.A.S.E. terminal. Lines are kept within the RobCo
// terminal width so they display without wrapping. Written in Gen. Chase's voice.

#include <string>

#include "dplc/sim.hpp"

namespace dplc {

inline constexpr std::size_t kTerminalWidth = 40;

std::string threatReport(const LogisticsSim& sim, const RoadGraph& graph, std::size_t maxLines = 12);
std::string convoyReport(const LogisticsSim& sim, const RoadGraph& graph, std::size_t maxLines = 12);
std::string statsReport(const LogisticsSim& sim);
// The guns, for the player: "Guns: ready, 3 shells", "Guns: reloading, 5 h", "Guns: no
// shells at The Castle", ... With a target: range and spotter too. "" before Old Guns.
std::string gunsLine(const LogisticsSim& sim, const Vec2* target = nullptr);
// Our checkpoints, then unheld chokepoints by danger.
std::string chokepointReport(const LogisticsSim& sim, const RoadGraph& graph, std::size_t maxLines = 10);
// Sectors: owner, garrison, frontline, attacks. Plain lines, no Chase voice.
std::string warReport(const LogisticsSim& sim, std::size_t maxLines = 12);
// Battles under way: id, kind, sector, round, plan, men, morale.
std::string battleReport(const LogisticsSim& sim, std::size_t maxLines = 12);
// C.H.A.S.E.'s morning report: the army, the arsenal,
// the land, battles, spies and what needs the General. System text, 40-char lines.
std::string dailyReport(const LogisticsSim& sim);
// The named soldiers: rank, name, where they are.
std::string rosterReport(const LogisticsSim& sim, std::size_t maxLines = 14);
// What a named soldier is doing now, in a few words ("ready", "front commander", ...).
std::string soldierDoing(const LogisticsSim& sim, const Soldier& s);
// One named soldier: rank, what he does, his record in numbers, then `lines` lines of his
// record, newest first, from `skip` lines back.
std::string soldierProfile(const LogisticsSim& sim, std::uint32_t id, std::size_t skip, std::size_t lines);
std::string sosMessage(const SimEvent& e, const RoadGraph& graph, const LogisticsSim* sim = nullptr);

// Fits a string into `width` columns, cutting with "." if needed.
std::string fit(const std::string& s, std::size_t width);

}  // namespace dplc

#include "gamecode.hpp"
#include "place_knowledge.hpp"

#include "dplc/config.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <ranges>

namespace dplc::plugin {
namespace {

PlaceMentions mentions;
std::vector<std::int32_t> topicIds;
std::vector<std::uint32_t> noteIds;
std::size_t nextNote = 0;
bool subtitleProbePassed = false;
bool probeStarted = false;

const auto& Table(MentionKind kind) { return mentions[static_cast<std::size_t>(kind)]; }

std::string SpeakerName(RE::TESFormID speaker) {
    auto* form = speaker ? RE::TESForm::GetFormByID(speaker) : nullptr;
    if (const auto* actor = form ? form->As<RE::TESObjectREFR>() : nullptr) form = actor->GetObjectReference();
    if (!form) return {};
    const auto name = RE::TESFullName::GetFullName(*form);
    return std::string(name.substr(0, 48));
}

void ApplyMentions(LogisticsSim& sim, MentionKind kind, std::uint32_t form, std::uint16_t item = 0,
                   RE::TESFormID speaker = 0, bool tuned = false) {
    const auto& entries = Table(kind);
    const auto row = entries.find(placeMentionKey(form, item));
    if (row == entries.end()) return;
    for (const auto& entry : row->second) {
        if (entry.radio && !tuned) continue;
        std::string source;
        switch (kind) {
            case MentionKind::Dialogue: {
                if (entry.radio) {
                    source = "Heard on the radio";
                    break;
                }
                const auto name = SpeakerName(speaker ? speaker : entry.speaker);
                source = name.empty() ? "Heard in dialogue" : "Heard from " + name;
                break;
            }
            case MentionKind::Book: source = "Read in a note"; break;
            case MentionKind::Holotape: source = "Learned from a holotape"; break;
            case MentionKind::Terminal: source = "Read on a terminal"; break;
        }
        sim.learnSite(entry.site, static_cast<KnowledgeLevel>(entry.level), source, entry.holder);
    }
}

bool AddressIsData(REL::ID id, std::size_t bytes) {
    return IsGameData(REL::Relocation<std::uintptr_t>{id}.address(), bytes);
}

bool ReadSubtitles(LogisticsSim& sim, const Balance& balance) {
    static const bool available =
        AddressIsData(RE::ID::SubtitleManager::Singleton, sizeof(void*)) &&
        AddressIsData(RE::ID::SubtitleManager::RWLock, sizeof(RE::BSReadWriteLock)) &&
        IdIsGameCode(RE::ID::BSSpinLock::BSReadWriteLock::lock_read, "place subtitle probe");
    if (!available) return false;
    struct Line { RE::TESFormID topic; RE::ObjectRefHandle speaker; float distance; };
    std::array<Line, 16> lines{};
    std::size_t count = 0;
    if (auto* manager = RE::SubtitleManager::GetSingleton()) {
        const RE::BSAutoReadLock lock{RE::SubtitleManager::GetRWLock()};
        for (const auto& line : manager->subtitlePriorityArray) {
            if (line.topicInfo && count < lines.size())
                lines[count++] = {line.topicInfo->GetFormID(), line.speaker, line.distFromPlayer};
        }
    }
    if (count == 0) return false;
    if (!subtitleProbePassed) {
        const auto* general = RE::GetINISetting("bGeneralSubtitles:Interface");
        const auto* dialogue = RE::GetINISetting("bDialogueSubtitles:Interface");
        if (general && dialogue && !general->GetBinary() && !dialogue->GetBinary()) {
            Log("Place probe: subtitles off; " + std::to_string(count) + " dialogue entries, INFO " + std::to_string(lines[0].topic));
            subtitleProbePassed = true;
        }
    }
    static const bool canReadRadio = IdIsGameCode(RE::ID::RadioManager::QPlayerRadioEnabled, "place radio probe");
    const bool tuned = canReadRadio && RE::RadioManager::QPlayerRadioEnabled();
    for (std::size_t i = 0; i < count; ++i) {
        const auto& line = lines[i];
        if (line.topic > 0x00FFFFFF || !Table(MentionKind::Dialogue).contains(placeMentionKey(line.topic))) continue;
        const auto speaker = line.speaker.get();
        if (speaker && std::isfinite(line.distance) && line.distance >= 0.0f && line.distance <= balance.knowledgeHearingRange) {
            ApplyMentions(sim, MentionKind::Dialogue, line.topic, 0, speaker->GetFormID(), tuned);
        } else if (tuned) {
            const auto& row = Table(MentionKind::Dialogue).at(placeMentionKey(line.topic));
            if (std::all_of(row.begin(), row.end(), [](const auto& m) { return m.radio; }))
                ApplyMentions(sim, MentionKind::Dialogue, line.topic, 0, 0, true);
        }
    }
    return true;
}

void ReadTerminal(LogisticsSim& sim) {
    auto* ui = RE::UI::GetSingleton();
    if (!ui) return;
    auto menu = ui->GetMenu<RE::TerminalMenu>();
    if (!menu || !menu->OnStack() || menu->menuItemList.empty()) return;
    const auto* terminal = menu->menuItemList[0].terminal;
    if (!terminal || terminal->GetFormID() > 0x00FFFFFF) return;
    using Mode = RE::TerminalMenu::Mode;
    if (menu->mode == Mode::kList) {
        ApplyMentions(sim, MentionKind::Terminal, terminal->GetFormID());
    } else if (menu->mode == Mode::kText) {
        const auto selected = menu->lastSelectionMap.find(const_cast<RE::BGSTerminal*>(terminal));
        if (selected == menu->lastSelectionMap.end() || selected->second >= menu->menuItemList.size()) return;
        const auto& item = menu->menuItemList[selected->second];
        if (item.terminal == terminal && item.menuItem)
            ApplyMentions(sim, MentionKind::Terminal, terminal->GetFormID(), item.menuItem->id);
    }
}

void ProbeFrame() {
    static RunawayGuard guard;
    static auto next = std::chrono::steady_clock::time_point{};
    const auto now = std::chrono::steady_clock::now();
    if (guard.Runaway()) {
        Log("Place probe stopped: task queue is not advancing by frames");
        return;
    }
    if (now >= next) {
        auto& rt = Runtime::Get();
        // the frame never waits for a long native that holds the simulation: the next one looks
        const std::unique_lock lock(rt.Mutex(), std::try_to_lock);
        if (!lock) {
            NextFrameMain(ProbeFrame);
            return;
        }
        const auto& balance = rt.BalanceData();
        next = now + std::chrono::milliseconds(static_cast<int>(balance.knowledgeProbeSeconds * 1000.0));
        if (rt.Loaded() && RE::PlayerCharacter::GetSingleton() && !topicIds.empty()) {
            const auto revision = rt.Sim().knowledgeRevision();
            ReadSubtitles(rt.Sim(), balance);
            ReadTerminal(rt.Sim());
            for (int i = 0; i < balance.knowledgeCatchupPerTick && !noteIds.empty(); ++i) {
                const auto id = noteIds[nextNote++ % noteIds.size()];
                auto* note = RE::TESForm::GetFormByID<RE::BGSNote>(id);
                if (note && note->hasBeenRead) ApplyMentions(rt.Sim(), MentionKind::Holotape, id);
            }
            if (revision != rt.Sim().knowledgeRevision()) InvalidateMapCaches();
        }
    }
    NextFrameMain(ProbeFrame);
}

std::vector<std::int32_t> KnowledgeBatch(std::monostate, std::int32_t start) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded()) return {};
    const auto& balance = rt.BalanceData();
    if (start < 0) {
        auto* tes = RE::TES::GetSingleton();
        auto* player = RE::PlayerCharacter::GetSingleton();
        std::vector<std::int32_t> refs;
        if (tes && player && !Table(MentionKind::Book).empty()) {
            tes->ForEachReferenceInRange(player, static_cast<float>(balance.knowledgeHearingRange), [&](RE::TESObjectREFR* ref) {
                const auto* base = ref ? ref->GetObjectReference() : nullptr;
                if (base && Table(MentionKind::Book).contains(placeMentionKey(base->GetFormID())))
                    refs.push_back(static_cast<std::int32_t>(ref->GetFormID()));
                return refs.size() >= 64 ? RE::BSContainer::ForEachResult::kStop : RE::BSContainer::ForEachResult::kContinue;
            });
        }
        return refs;
    }
    const auto first = std::min(topicIds.size(), static_cast<std::size_t>(start));
    const auto end = std::min(topicIds.size(), first + static_cast<std::size_t>(balance.knowledgeCatchupPerTick));
    return {topicIds.begin() + first, topicIds.begin() + end};
}

void ObserveMentions(std::monostate, std::int32_t kind, std::vector<std::int32_t> heard) {
    auto& rt = Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    if (!rt.Loaded() || kind < 0 || kind > 1) return;
    const auto revision = rt.Sim().knowledgeRevision();
    for (const auto id : heard) if (id > 0 && id <= 0x00FFFFFF)
        ApplyMentions(rt.Sim(), static_cast<MentionKind>(kind), static_cast<std::uint32_t>(id));
    if (revision != rt.Sim().knowledgeRevision()) InvalidateMapCaches();
}

}  // namespace

void LoadPlaceMentions(const std::string& text) {
    mentions = {};
    topicIds.clear();
    noteIds.clear();
    nextNote = 0;
    if (text.empty()) return;
    ConfigReport report;
    if (!loadPlaceMentions(text, mentions, report)) {
        for (const auto& error : report.errors) Log(error);
        return;
    }
    for (const auto& [key, row] : Table(MentionKind::Dialogue)) {
        if (!row.empty()) topicIds.push_back(static_cast<std::int32_t>(key >> 16));
    }
    for (const auto& [key, row] : Table(MentionKind::Holotape)) {
        if (!row.empty()) noteIds.push_back(static_cast<std::uint32_t>(key >> 16));
    }
    Log("Place mentions: " + std::to_string(topicIds.size()) + " dialogue records");
}

void StartPlaceProbe() {
    if (!probeStarted) probeStarted = NextFrameMain(ProbeFrame);
}

bool BindPlaceKnowledge(RE::BSScript::IVirtualMachine& vm) {
    vm.BindNativeMethod(kScript, "KnowledgeBatch", KnowledgeBatch, false);
    vm.BindNativeMethod(kScript, "ObserveMentions", ObserveMentions, false);
    return true;
}

}  // namespace dplc::plugin

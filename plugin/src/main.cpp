// F4SE entry point: registers the co-save record and the Papyrus natives.
//
// Built with libxse CommonLibF4 (AE 1.11.x); see plugin/README.md.

#include <format>
#include <mutex>
#include <string_view>
#include <vector>

#include "F4SE/F4SE.h"
#include "RE/Fallout.h"

#include "papyrus.hpp"
#include "place_knowledge.hpp"
#include "plan3d.hpp"
#include "runtime.hpp"

namespace {

constexpr std::uint32_t kRecordMain = 'MAIN';
constexpr std::uint32_t kRecordVersion = 1;

class MenuPauseSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& a_event,
                                          RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override {
        const auto* ui = RE::UI::GetSingleton();
        dplc::plugin::PerfSetMenuPaused(ui && ui->menuMode > 0);

        if (a_event.menuName == std::string_view("SleepWaitMenu")) {
            dplc::plugin::OnSleepWaitMenu(a_event.opening);  // an attack where he rests wakes him
        }
        if (a_event.menuName == std::string_view("DPLCMenu")) {
            if (a_event.opening) {
                OnDplcMenuOpen(ui);
            } else {
                dplc::plugin::plan3d::Close();  // the room's 3D goes with the window
                ResetOverlay();
            }
        }
        return RE::BSEventNotifyControl::kContinue;
    }

    void ResetOverlay() {
        bool restoreBlur = false;
        bool savedBlur = false;
        bool showHud = false;
        {
            std::scoped_lock lock(mutex_);
            if (!dplcMenuOpen_) return;
            dplcMenuOpen_ = false;
            restoreBlur = hasSavedBlur_;
            savedBlur = savedBlurDisable_;
            hasSavedBlur_ = false;
            savedBlurDisable_ = false;
            showHud = hidHudMenu_;
            hidHudMenu_ = false;
        }
        if (restoreBlur) {
            if (auto* blurDisable = RE::ImageSpaceEffectFullScreenBlur::GetDisable()) {
                *blurDisable = savedBlur;
            }
        }
        if (showHud) {
            if (auto* queue = RE::UIMessageQueue::GetSingleton()) {
                queue->AddMessage(RE::BSFixedString("HUDMenu"), RE::UI_MESSAGE_TYPE::kShow);
            }
        }
    }

private:
    void OnDplcMenuOpen(const RE::UI* a_ui) {
        bool shouldHideHud = false;
        {
            std::scoped_lock lock(mutex_);
            if (dplcMenuOpen_) return;
            dplcMenuOpen_ = true;
            if (auto* blurDisable = RE::ImageSpaceEffectFullScreenBlur::GetDisable()) {
                savedBlurDisable_ = *blurDisable;
                hasSavedBlur_ = true;
                *blurDisable = true;
            }
            if (a_ui && a_ui->GetMenuOpen(RE::BSFixedString("HUDMenu"))) {
                hidHudMenu_ = true;
                shouldHideHud = true;
            }
        }
        if (shouldHideHud) {
            if (auto* queue = RE::UIMessageQueue::GetSingleton()) {
                queue->AddMessage(RE::BSFixedString("HUDMenu"), RE::UI_MESSAGE_TYPE::kHide);
            }
        }
        // The window's 3D view (plan3d) is drawn by a UI 3D renderer, and those are drawn only
        // while a menu that renders offscreen targets is open: the HUD is one (a model showed in
        // the console test with it open), and it is hidden here. Nothing of ours showed under the
        // window (2026-12-05). The window's registration carries the flag too (CommandWindow.psc).
        if (auto* ui = RE::UI::GetSingleton()) {
            if (const auto menu = ui->GetMenu(RE::BSFixedString("DPLCMenu"))) {
                menu->menuFlags.set(RE::UI_MENU_FLAGS::kRendersOffscreenTargets);
                dplc::plugin::Log("Command window flags 0x" + std::format("{:X}", menu->menuFlags.underlying()) + ", depth " +
                                  std::to_string(static_cast<int>(menu->depthPriority)));
            }
        }
    }

    std::mutex mutex_;
    bool dplcMenuOpen_ = false;
    bool hasSavedBlur_ = false;
    bool savedBlurDisable_ = false;
    bool hidHudMenu_ = false;
};

MenuPauseSink& GetMenuPauseSink() {
    static MenuPauseSink s_sink;
    return s_sink;
}

void ResetDplcMenuOverlay() {
    GetMenuPauseSink().ResetOverlay();
}

void RegisterMenuPauseSink() {
    static bool s_registered = false;
    if (s_registered) return;
    if (auto* ui = RE::UI::GetSingleton()) {
        ui->RegisterSink<RE::MenuOpenCloseEvent>(&GetMenuPauseSink());
        dplc::plugin::PerfSetMenuPaused(ui->menuMode > 0);
        s_registered = true;
    }
}

void OnSave(const F4SE::SerializationInterface* a_intfc) {
    auto& rt = dplc::plugin::Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::vector<std::uint8_t> bytes;
    rt.Save(bytes);
    if (bytes.empty()) return;
    if (!a_intfc->OpenRecord(kRecordMain, kRecordVersion) ||
        !a_intfc->WriteRecordData(bytes.data(), static_cast<std::uint32_t>(bytes.size()))) {
        dplc::plugin::Log("Failed to write co-save record");
    }
}

void OnLoad(const F4SE::SerializationInterface* a_intfc) {
    auto& rt = dplc::plugin::Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    std::uint32_t type = 0, version = 0, length = 0;
    while (a_intfc->GetNextRecordInfo(type, version, length)) {
        if (type != kRecordMain) continue;
        std::vector<std::uint8_t> bytes(length);
        if (length && a_intfc->ReadRecordData(bytes.data(), length) != length) {
            dplc::plugin::Log("Short read on co-save record; ignoring it");
            continue;
        }
        rt.Load(bytes);
    }
}

void OnRevert(const F4SE::SerializationInterface*) {
    dplc::plugin::ResetCheckpointPayment();
    ResetDplcMenuOverlay();
    dplc::plugin::PerfReset();
    auto& rt = dplc::plugin::Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    rt.Revert();
}

void OnMessage(F4SE::MessagingInterface::Message* a_msg) {
    if (!a_msg) return;
    switch (a_msg->type) {
        case F4SE::MessagingInterface::kGameDataReady: {
            {
                auto& rt = dplc::plugin::Runtime::Get();
                std::scoped_lock lock(rt.Mutex());
                rt.LoadData();
            }
            dplc::plugin::InstallCrashNote();  // late, after the game set its own filter
            RegisterMenuPauseSink();
            dplc::plugin::RegisterDeathEventSink();
            dplc::plugin::RegisterWorldEventSinks();
            dplc::plugin::StartPlaceProbe();
            break;
        }
        case F4SE::MessagingInterface::kPreSaveGame:
            dplc::plugin::PerfPause();
            break;
        case F4SE::MessagingInterface::kPostSaveGame:
            dplc::plugin::PerfResume();
            break;
        case F4SE::MessagingInterface::kPreLoadGame:
            dplc::plugin::plan3d::Close();
            ResetDplcMenuOverlay();
            dplc::plugin::PerfReset();
            break;
        case F4SE::MessagingInterface::kPostLoadGame:
            dplc::plugin::PerfReset();
            break;
        default:
            break;
    }
}

}  // namespace

// F4SEPlugin_Version is generated by the commonlibf4.plugin rule (plugin/xmake.lua):
// Address Library, layout dependent, no sig scanning, RUNTIME_LATEST.
// This build targets AE (1.11.x) only; Old-Gen needs a separate build (F4SEPlugin_Query).

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se) {
    // DPLC writes its own plain DPLC.log (see Log()); the library's spdlog file would
    // use the same name.
    F4SE::Init(a_f4se, {.log = false});
    dplc::plugin::Log("DPLC loading");

    if (auto* ser = F4SE::GetSerializationInterface()) {
        ser->SetUniqueID('DPLC');
        ser->SetSaveCallback(OnSave);
        ser->SetLoadCallback(OnLoad);
        ser->SetRevertCallback(OnRevert);
    } else {
        dplc::plugin::Log("No serialization interface; aborting");
        return false;
    }

    if (auto* papyrus = F4SE::GetPapyrusInterface()) {
        papyrus->Register(dplc::plugin::RegisterPapyrus);
    }
    dplc::plugin::plan3d::RegisterScaleform();  // the Places page's 3D room view
    if (auto* messaging = F4SE::GetMessagingInterface()) {
        messaging->RegisterListener(OnMessage);
    }
    return true;
}

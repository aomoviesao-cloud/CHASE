// F4SE entry point: registers the co-save record and the Papyrus natives.
//
// STATUS: written against CommonLibF4 but not yet compiled (needs Windows + MSVC).
// Expect small API-name fixes on the first build; see plugin/README.md.

#include <vector>

#include "F4SE/F4SE.h"
#include "RE/Fallout.h"

#include "papyrus.hpp"
#include "runtime.hpp"

namespace {

constexpr std::uint32_t kRecordMain = 'MAIN';
constexpr std::uint32_t kRecordVersion = 1;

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
    auto& rt = dplc::plugin::Runtime::Get();
    std::scoped_lock lock(rt.Mutex());
    rt.Revert();
}

void OnMessage(F4SE::MessagingInterface::Message* a_msg) {
    if (a_msg && a_msg->type == F4SE::MessagingInterface::kGameDataReady) {
        auto& rt = dplc::plugin::Runtime::Get();
        std::scoped_lock lock(rt.Mutex());
        rt.LoadData();
    }
}

}  // namespace

// Next-Gen (1.10.980+) version data. Old-Gen builds use F4SEPlugin_Query below.
extern "C" DLLEXPORT constinit auto F4SEPlugin_Version = []() noexcept {
    F4SE::PluginVersionData data{};
    data.PluginName("DPLC");
    data.AuthorName("aomzamoodkung");
    data.UsesAddressLibrary(true);
    data.UsesSigScanning(false);
    data.IsLayoutDependent(true);
    data.HasNoStructUse(false);
    data.CompatibleVersions({F4SE::RUNTIME_LATEST});
    return data;
}();

extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Query(const F4SE::QueryInterface* a_f4se,
                                                   F4SE::PluginInfo* a_info) {
    a_info->infoVersion = F4SE::PluginInfo::kVersion;
    a_info->name = "DPLC";
    a_info->version = 1;
    return !a_f4se->IsEditor();
}

extern "C" DLLEXPORT bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* a_f4se) {
    F4SE::Init(a_f4se);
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
    if (auto* messaging = F4SE::GetMessagingInterface()) {
        messaging->RegisterListener(OnMessage);
    }
    return true;
}

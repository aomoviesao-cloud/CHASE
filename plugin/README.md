# DPLC F4SE plugin

Thin game layer around `core/`. It owns the co-save record, binds the
`DPLC:Native` Papyrus functions and reads `Data/DPLC/*.json`.

> **Status:** written against CommonLibF4 but **not compiled yet** — it needs
> Windows + Visual Studio. The first build will probably need a few small
> API-name fixes (CommonLibF4 forks differ slightly). Paste the compiler errors
> back into the chat and they get fixed.

## Requirements

- Windows 10/11, Visual Studio 2022 with the "Desktop development with C++" workload
- CMake 3.21+
- vcpkg
- A CommonLibF4 build that supports both Old-Gen (1.10.163) and Next-Gen
  (1.10.980+) through Address Library. The plugin itself does not hard-code any
  addresses.

## Build

```powershell
cd plugin
cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
```

Output: `build/Release/DPLC.dll` → goes to `Data/F4SE/Plugins/DPLC.dll`.

Optional auto-copy into your mod manager folder:

```powershell
cmake -B build -S . -DDPLC_DEPLOY_DIR="D:/MO2/mods/DPLC/F4SE/Plugins" ...
```

## Runtime files

| File | Where |
|---|---|
| `DPLC.dll` | `Data/F4SE/Plugins/` |
| `roads.json`, `zones.json`, `balance.json` | `Data/DPLC/` |
| Log | `Documents/My Games/Fallout4/F4SE/DPLC.log` |

## Thread safety

Papyrus natives run on VM threads; save/load callbacks on the main thread. Every
entry point takes `Runtime::Mutex()`. Natives do small, bounded work only.

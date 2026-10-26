# CLAUDE.md

Project: **Dynamic Faction Patrol & Logistics Commander (DPLC)**, a Fallout 4 mod.
Owner talks in Thai; reply in Thai unless asked otherwise. Code, comments and
in-game text are in English.

## What exists (Phase 1)

- `core/` — pure C++20 simulation, no game headers. Road graph + A*, threat zones,
  cargo, caravans, ambush/SOS, raids → loot ledger, checkpoints, save format,
  JSON config, terminal reports. 19 unit tests, ASan/UBSan clean.
- `plugin/` — F4SE DLL on CommonLibF4 (co-save, Papyrus natives). **Written but
  never compiled yet.** Expect API-name fixes on the first MSVC build.
- `papyrus/` — Controller, ConvoyCrate, Terminal, Debug scripts. **Never compiled
  yet.** Needs F4SE script sources.
- `data/DPLC/` — roads/zones/balance JSON. **Road positions are placeholders**
  until captured in game with `player.getpos`.
- `docs/` — DESIGN.md (architecture, phases), TESTING.md (4 test levels),
  CHASE_TERMINAL.md (holotape text).

Current step: **TESTING.md Level 1** — build `DPLC.dll` on Windows and confirm it
loads (DPLC.log). Then Level 2 (console tests with `cgf "DPLC:Debug..."`).

## Commands

```
cmake -S core -B core/build && cmake --build core/build
core/build/dplc_core_tests            # must stay green
core/build/dplc_cli data/DPLC         # validate data after editing JSON
cmake -S plugin -B plugin/build -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%/scripts/buildsystems/vcpkg.cmake
cmake --build plugin/build --config Release
```

## Rules

- **Human-made creative work stays human.** `docs/CHASE_TERMINAL.md` and all
  Chase lines in code were written by a hired writer. Do not rewrite them; only
  fix technical problems (line width, typos) and say what you changed. Art,
  icons, dialogue and logs are done by humans. AI does code.
- Terminal page lines ≤ 40 characters; short system lines ≤ 60. Plain ASCII.
- Never edit vanilla records in `DPLC.esp`; detect other mods at runtime
  (UFO4P, We Are The Minutemen, You and What Army 2, Addictol, SS2).
- Must support Old-Gen (1.10.163) and Next-Gen (1.10.980+) via Address Library.
  No hard-coded addresses.
- No save bloat: simulation state lives in C++ / co-save; spawned actors are
  `Delete()`d; Papyrus never loops over the whole network.
- Keep `core/` free of game headers so it stays testable on any OS. Add a unit
  test for every rule change in the simulation.
- Lore: no post-war things (Brahmin, Minutemen, etc.) in Chase's pre-war text.
- Back up by committing and pushing to GitHub (`origin/main`) after each piece of
  work.

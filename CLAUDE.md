# CLAUDE.md

Project: **Dynamic Faction Patrol & Logistics Commander (DPLC)**, a Fallout 4 mod.
Owner talks in Thai; reply in Thai unless asked otherwise. Code, comments and
in-game text are in English.

## What exists (Phase 1)

- `core/` — pure C++20 simulation, no game headers. Road graph + A*, threat zones,
  cargo, caravans, ambush/SOS, raids → loot ledger, checkpoints, save format,
  JSON config, terminal reports, Phase 2 war layer (sectors held until retaken,
  frontline, faction doctrine, counterattacks, defend/withdraw, manpower,
  garrisons), escorts (rank rule, morale), quest factions/remnants, battles in
  rounds (battle.hpp: plans, enemy learning, supply, checkpoints, commanders),
  occupied settlements and liberation, assault-taken lair sweep.
  53 unit tests (sanitizers last run before the war layer).
- `plugin/` — F4SE DLL on libxse CommonLibF4 (git submodule `plugin/lib/commonlibf4`,
  built with xmake). Co-save, Papyrus natives. **Compiles (AE 1.11.x); loads in
  game (Level 1 passed 2026-10-26 on 1.11.240, F4SE 0.7.9).**
- `papyrus/` — Controller, ConvoyCrate, Terminal, Debug, Plugin (natives) scripts.
  **All compile** (CK PapyrusCompiler 2.8 + F4SE sources). The natives script is
  `DPLC:Plugin` because `Native` is a Papyrus keyword.
- `data/DPLC/` — roads/zones/balance JSON. Road nodes are the game's map markers
  (read from Fallout4.esm with `tools/esm/`, 2026-11-01); bridges without a
  marker were logged in game with `DPLC:Debug.Mark`.
- `docs/` — DESIGN.md (architecture, phases), TESTING.md (4 test levels),
  CHASE_TERMINAL.md (holotape text).

**Start here:** `docs/PHASE2_DESIGN.md` ("Status", "Open questions") has the current
state (the old Phase 1 checklist was removed 2026-11-11; it is in git history). The crate is done (2026-10-30: destination name in the menu,
cycling, cargo seen in the workbench). Mod detection is logged. **Phase 2** is
agreed with the owner: `docs/PHASE2_DESIGN.md` (territory/frontline war, faction
doctrine, Minutemen manpower, escorts by faction, player-led assaults; Brahmin
only). Round 1 (war layer) code done 2026-10-30, not yet seen in game; the owner
did CK part E 2026-10-30 (`QUEST_VERSION` 3); the attack menu works in game. Round 2 (escorts) code done 2026-10-30, waits for CK part F. Rounds 4 (quest factions) and 5 (battles in rounds) code done 2026-10-31; recruiting and an ordered assault seen working in game 2026-10-31. Owner answered the 3 open questions 2026-10-31 (occupied settlements in our system only, settlers stay; assault-taken lairs swept of generic enemies; interior assaults later): code done, installed, 54 tests. CK parts F and G done 2026-10-31 (`QUEST_VERSION` 4: Liberate objective 20, Defend objective 30). Failed Defend seen in game 2026-10-31 (Finch Farm). Package A (captive settlers, turrets off, break-out, off-screen uprisings; save v9, 55 tests) built 2026-10-31, not yet seen in game. Agreed but not built: packages B-D in docs/PHASE2_DESIGN.md "Occupation, uprisings, reinforcements". Roadmap agreed 2026-10-31 in PHASE2_DESIGN.md "Roadmap agreed": holotape first; CK part C (holotape) done 2026-10-31, QUEST_VERSION 5, seen working in game 2026-11-01; CK-compiled fragment scripts backed up in esp/Scripts/Fragments. Guns now cost shells/reload/spotter (built, not seen in game); a shells redesign (war industry, batteries, ammo runs) is agreed, not built: PHASE2_DESIGN.md "Shells". **Next session: read the 'Open questions' and 'Status' in docs/PHASE2_DESIGN.md first.** Console test commands: DPLC:Debug (War, Troops, Assault, Raid, Battles, Recruit...). CK part D
(real coordinates) started 2026-11-01: the network was rebuilt from map markers
and the 4 unmarked bridges logged in game (installed; convoys on the new roads
not yet seen in game).
Automatic + chosen checkpoints built 2026-11-01 (construction convoys, tiers by danger, quiet posts mothballed; save v13, 59 tests; console test of the first version passed; not yet seen
in game; CK part H done 2026-11-01; holotape menu, chosen and automatic builds seen working in game; not yet seen: ambushed construction convoy, mothballing). 3D sets near the player built 2026-11-01; first looks in game showed no readable post, so the set now finds its own ground (DLL `PlanCheckpointSet`: roads and vanilla obstacles from `data/DPLC/site_refs.json` written by `tools/esm/site_refs.py`, since vanilla statics are precombined and not loaded as references; mods' objects from loaded references; core `placement.hpp`; `dplc_cli data/DPLC --set <node> <tier>` draws the plan as SVG; 61 tests; not yet seen in game). Tune with `cgf "DPLC:Debug.CheckpointSet"` after editing Data\DPLC\balance.json. Guard tower climbed in game 2026-11-01. Enemy (Gunner) checkpoints, capture/blow up, feints and distant-battle effects built 2026-11-01 (save v14, 62 tests, 171 natives), installed, not yet seen in game; holotape items need CK part I (docs/CK_SETUP.md); see PHASE2_DESIGN.md "Enemy checkpoints". Creatures (ghouls, mirelurks, roaming deathclaws) and the Forged built 2026-11-01 (save v15, 63 tests, 23 sectors, 173 natives), not yet seen in game; see "More enemy factions". 2026-11-11: fixes from play (no game Location markers: they crashed), 3D plans, battle notes, held sectors in 3D, holotape one-page Order/Battle menus and Garrison box (waits for CK part J, then QUEST_VERSION 6), placeholder War Map art, DPLC.log keeps 3 old runs; see PHASE2_DESIGN.md "Talk of 2026-11-08". Bug lists from play live in the session notes folder. Second batch 2026-11-11 (save v18, core/src/war2.cpp, 69 tests): arsenal, salvage, army cap, enemy plans, named soldiers (data/DPLC/names.json), spies, front commander, morning report, provinces, rear camps, barricades, 3D barrage; CK part K pending. Third batch 2026-11-11 (save v19, core/src/war3.cpp, 70 tests, 231 natives): enemy relief armies, enemy feints (they learn if we take the bait), quartermaster supply runs (Command item 9, added to CK part K); installed, not yet seen in game. Code-drawn placeholder art removed (owner): the War Map will use the game's own Pip-Boy map and icons; README rewritten in a plain technical tone. CK parts J, K, L, M done 2026-11-11 (esp backed up, QUEST_VERSION 7): one-page Order/Battle menus, Garrison box, Command menu (9 items), army map markers (aliases 17-19, objective 50), barricade package (aliases 20-21, DPLC_HoldBarricade with a combat override list); the disguised agent wears a vanilla Minuteman hat. Installed, not yet seen in game. 2026-11-12 (save v20, core/src/war4.cpp, 73 tests, 238 natives): checkpoint size by choice (CK part O pending), posts anywhere on a road (roadside nodes added in play, saved first, us and enemy), sites: 310 places with lore roles in data/DPLC/sites.json (tools/esm/sites.py) developing with the provinces, upkeep, enemy sites, difficulty, 3D looks; see PHASE2_DESIGN.md "Built 2026-11-12".

Current step: **TESTING.md Level 3** — Creation Kit setup. The owner clicks in the
CK following `docs/CK_SETUP.md` (English since 2026-10-31, owner's request; one part at a time: A Controller quest,
B crate, C terminal, D real road coordinates). Part A is done in the CK
(2026-10-26): `DPLC.esp` = one new QUST, master Fallout4.esm only; backup in
`esp/` (see `esp/README.md`). A4 in-game check passed: the quest ticks by itself
and an SOS shows the objective and a map marker (seen with a 6h hold forced in
balance.json). Fixed: an ambush that starts and ends in one tick (sleeping,
catch-up after load) is only reported, it no longer flashes the objective.
SOS hold is now dynamic (owner's choice): player's run time to the SOS x escort
strength, see `docs/SOS_HOLD_TIME.md`. Verified in game 2026-10-27: player at
Sanctuary, SOS at Sanctuary Bridge -> 0.4 h; player at The Castle, same spot ->
6.0 h (max) with the objective shown.
Owner's plan (2026-10-27): for now the player simply gets the C.H.A.S.E.
holotape when the mod is installed. Later, when the mod grows, a quest gives it
instead (US Army robot contacts the player as a soldier/lawyer; the base answers
only to Chase; the chosen faction counts as the US Army unless it is the
Brotherhood). Story, dialogue and holotape logs stay human-written.
Part B code done (2026-10-27): the convoy crate shows a 4-button menu
(Message `DPLC_ConvoyCrateMenu`: Dispatch / Change destination / Open / Cancel),
finds its own settlement (nearest settlement node) and cycles destinations. The
five settlement nodes in roads.json now have their real workshop positions and
`form` (deliveries go to the workbench). Part B done in the CK 2026-10-27
(MESG, CONT, COBJ; all new records, see `esp/README.md`). In-game test
2026-10-27: build, menu, dispatch and "delivered" work, but 81 .308 rounds never
reached Abernathy's workbench (fixed; seen arriving 2026-10-30). Suspect was: `TESDataHandler::LookupForm` (TESFile
layout on 1.11.240); Papyrus now resolves node forms with Game.GetFormFromFile
via NodeFormFile/NodeFormID and warns on screen instead of dropping cargo
silently; the DLL logs "Form not found". Destination menu is dynamic (owner's
request; Phase 2 will let settlements be lost): DPLC_Controller has location
aliases DestSlot1..9 (IDs 1..9) and DestChosen (ID 10); the crate's menus print
them with <Alias=...>, buttons hide via `GetValue DPLC_DestinationSlots > n` on the
player (an AVIF: this CK cannot pick a Global in a button condition); settlements
carry their LCTN in roads.json "location". CK step B6 done 2026-10-27 (esp
checked: alias IDs, conditions and properties as the scripts expect); text
replacement on message buttons is not yet verified in game. In game the menus
showed `[...]` and one blank button: the save's running quest predates the
aliases. Fix (2026-10-30, not yet seen in game): `DPLC:Controller.QUEST_VERSION`
restarts the quest once on load when it changes; bump it whenever the esp
changes the quest's aliases/objectives/stages. Diagnostic:
`cgf "DPLC:Debug.CrateMenu" "sanctuary"` (in game: aliases filled, AV 4, but
FO4 leaves `<Alias=...>` on message BUTTONS blank; only message text is
replaced). Then the main menu text showed `[...]` too, with DestChosen filled:
alias tokens do not resolve in these messages at all. Cause: messages read
the quest's stored instance text (only written for "Stores Text" aliases).
Fix: native `SetAliasText` writes that entry on every fill; verified in game
2026-10-30 (main menu shows `Destination: Red Rocket Truck Stop`). Message
BUTTONS never get text replacement (blank), so "Change destination" cycles and
the main menu names the pick; the list menu, AV and DestSlot aliases are unused.
The owner rejected HUD notifications for the destination (they show only after
the box closes). CK tip: pick the
condition function with the button above the dropdown, then Tab, before
choosing its parameter, or the parameter picker stays on ObjectID.
CK prompts: "Rename Confirmation" -> Yes; "Create New Object?" -> No. The owner will change the terminal (part C) later and
tell us how. The CK UI differs from older guides: new cells are made by
right-clicking the list in World > Cells; properties use Filter + Pick Object.
Level 2 passed in game (2026-10-26): Status, ShowThreat, ShowChokepoints,
SendTestConvoy, Tick, AddCheckpoint, save/load with a manual save (16% before and
after), forced ambush (SOS, one convoy repelled, one RAIDED with cargo at the
Corvega lair). Found and fixed on the way: the first pump after loading a save
dropped the hours passed since the load (now `LogisticsSim::advanceTo`; verified
in game: load, wait 3h, first Tick shows events). Saves made with the old DLL
catch up the lost hours once on their first tick after loading.
Level 1 passed: F4SE loads DPLC.dll and DPLC.log shows the expected lines. The owner installs the mod through Vortex
(`Vortex.exe --game fallout4 --install-archive <zip>`; auto enable + deploy on).
The Creation Kit is installed; `xmake dplc-papyrus` extracts its Base.zip into
`out/papyrus-src/` (never into the game folder).

## Commands

```
cmake -S core -B core/build && cmake --build core/build --config Release
core/build/Release/dplc_core_tests    # must stay green
core/build/Release/dplc_cli data/DPLC # validate data after editing JSON
git submodule update --init --recursive
cd plugin && xmake build              # -> plugin/build/windows/x64/releasedbg/DPLC.dll
xmake dplc-papyrus --game="D:\SteamLibrary\steamapps\common\Fallout 4"  # -> out/papyrus/Scripts
xmake dplc-package                    # -> out/dist/DPLC-<version>.zip for Vortex/MO2
```

On the owner's Windows machine: VS 2022 Build Tools (MSVC 14.44, CMake 3.31) and
xmake 3.1 are installed but not on PATH for every shell; Git comes from GitHub
Desktop and has no credentials, so the owner pushes from GitHub Desktop.

## Rules

- **Human-made creative work stays human.** `docs/CHASE_TERMINAL.md` and all
  Chase lines in code were written by a hired writer. Do not rewrite them; only
  fix technical problems (line width, typos) and say what you changed. Art,
  icons, dialogue and logs are done by humans. AI does code.
- Terminal page lines ≤ 40 characters; short system lines ≤ 60. Plain ASCII.
- Never edit vanilla records in `DPLC.esp`; detect other mods at runtime
  (UFO4P, We Are The Minutemen, You and What Army 2, Addictol, SS2).
- Game versions: the current build targets Anniversary Edition (1.11.x, owner
  plays 1.11.240) via Address Library. Old-Gen (1.10.163) and Next-Gen
  (1.10.980+) builds come later (owner's decision, 2026-10-26). No hard-coded
  addresses.
- No save bloat: simulation state lives in C++ / co-save; spawned actors are
  `Delete()`d; Papyrus never loops over the whole network.
- Keep `core/` free of game headers so it stays testable on any OS. Add a unit
  test for every rule change in the simulation.
- Lore: no post-war things (Brahmin, Minutemen, etc.) in Chase's pre-war text.
- Back up by committing and pushing to GitHub (`origin/main`) after each piece of
  work.

# Testing DPLC

Test in order. Each level builds on the previous one.

---

## Level 0 — Core logic (no game, no Windows)

Runs automatically in GitHub Actions (**core** workflow). A green check means all
C++ unit tests passed and `Data/DPLC/*.json` validated cleanly.

Locally (CMake + C++20 compiler):

```bash
cmake -S core -B core/build
cmake --build core/build --config Release
# POSIX single-config builds place binaries directly under core/build/
./core/build/Release/dplc_core_tests
./core/build/Release/dplc_cli data/DPLC sanctuary castle 24
```

Additional `dplc_cli` validation modes (`core/tools/dplc_cli.cpp`):

- `dplc_cli data/DPLC` — validates all JSON configs and prints Threat, Chokepoint,
  and War reports.
- `dplc_cli data/DPLC --provinces > grid.txt` — dumps the War Map province/claim grid
  and step timings.
- `dplc_cli data/DPLC --set <node> <tier> [building] > set.svg` — renders a top-down
  SVG plan of a 3D checkpoint set against `site_refs.json` obstacles (`tier`: `0..2`).

Run `dplc_cli` every time you edit any file in `data/DPLC/`.

---

## Level 1 — The DLL loads (no ESP, no Creation Kit)

1. Build `DPLC.dll` (see `plugin/README.md`).
2. Package in `plugin/` (`xmake dplc-package`; add `--full` to include `DPLC.esp`,
   CK terminal fragments, and `PLAYER_README.txt`) and install via MO2 or Vortex:
   ```
   Data/F4SE/Plugins/DPLC.dll
   Data/F4SE/Plugins/DPLC.pdb          (optional, for crash symbolication)
   Data/DPLC/roads.json
   Data/DPLC/zones.json
   Data/DPLC/balance.json
   Data/DPLC/sites.json
   Data/DPLC/wild.json
   Data/DPLC/footholds.json
   Data/DPLC/road_paths.json
   Data/DPLC/road_pieces.json
   Data/DPLC/site_refs.json
   Data/DPLC/names.json
   Data/Scripts/DPLC/*.pex             (from xmake dplc-papyrus)
   Data/Interface/DPLCMenu.swf         (from xmake dplc-ui)
   ```
3. Start Fallout 4 **through F4SE** and load any save.
4. Open `Documents/My Games/Fallout4/F4SE/DPLC.log`. Expected startup lines:
   ```
   DPLC loading
   Papyrus natives registered
   roads.json loaded cleanly
   ...
   DPLC network: 79 nodes, 106 roads, 66 zones, 312 sites
   ```

If the game crashes on start or the log is missing, collect `DPLC.log`, your game
runtime version, and the crash log (Buffout 4 / Crash Logger).

---

## Level 2 — Console smoke test & `DPLC:Debug` reference

1. Compile the Papyrus scripts (`xmake dplc-papyrus --game="<Fallout 4 folder>"`) and
   package (`xmake dplc-package`), then reinstall in MO2/Vortex.
2. Open the in-game console (`~`) and run the Level 2 smoke pass (works with only
   `DPLC.dll` + compiled scripts, no `DPLC.esp` required):

| Command | Expected |
|---|---|
| `cgf "DPLC:Debug.Status"` | `"No convoys on the road."` and an empty `LOGISTICS SUMMARY` |
| `cgf "DPLC:Terminal.ShowThreat"` | `C.H.A.S.E. THREAT INDEX` listing `[5]` roads (Quincy, Gunners Plaza, Red Rocket–Concord) and `[4]` Corvega roads |
| `cgf "DPLC:Terminal.ShowChokepoints"` | Priority `[ROAD]` and `[BRIDGE]` chokepoints (`Corvega Overpass [4]`, etc.) |
| `cgf "DPLC:Debug.SendTestConvoy" "sanctuary" "castle"` | `"Test convoy #1 sent: sanctuary -> castle"` + planned route |
| Wait 3 hours (`T`), then `cgf "DPLC:Debug.Tick"` | Notifications: departed / possible SOS |
| `cgf "DPLC:Debug.Status"` | Convoy progress % increases |
| Wait 16–20 more hours (`T`), `cgf "DPLC:Debug.Tick"` | Delivered (~18.5 h full trip) or RAIDED |
| `cgf "DPLC:Plugin.AddCheckpoint" "corvega_bridge" 1.0`, then `cgf "DPLC:Terminal.ShowThreat"` | Roads within `checkpointRange` (`8192` units) of Corvega Overpass (`Lexington - Corvega Overpass`, `Corvega Overpass - Corvega Assembly Plant`) drop in Threat Index; edges outside `8192` units (`Jalbert Brothers Disposal`, `College Square`) keep their raw threat |

**Save/load determinism test:** Send a test convoy, wait 2 hours, run `Tick` and
`Status`, note the progress %, then create a **manual save** (`Esc > Save`; autosaves
trigger before a wait finishes). Quit to desktop, relaunch, load that manual save, and
run `cgf "DPLC:Debug.Status"`. The convoy must resume at the exact saved progress %.

**Force an ambush:** Temporarily raise `ambushPerHour` values in `Data/DPLC/balance.json`
to `50`, then run `cgf "DPLC:Terminal.ReloadData"` in game. Any convoy entering a
hostile road is ambushed within minutes of game time. Restore `balance.json` afterward.

### `DPLC:Debug` command reference (`papyrus/Source/User/DPLC/Debug.psc`)

**Logistics & diagnostics**
- `cgf "DPLC:Debug.Status"` — shows `ConvoyReport()` and `StatsReport()`.
- `cgf "DPLC:Debug.SendTestConvoy" [from] [to]` (defaults `"sanctuary"`, `"castle"`) —
  dispatches a test cargo convoy (300 10mm rounds, 4 10mm pistols, 10 Stimpaks).
- `cgf "DPLC:Debug.Tick"` — advances the simulation to current game time and prints
  pending convoy events (for running without `DPLC_Controller`).
- `cgf "DPLC:Debug.CrateMenu" [origin]` (default `"sanctuary"`, needs `DPLC.esp`) —
  inspects `DPLC_Controller` destination alias slots and `DPLC_DestinationSlots`.
- `cgf "DPLC:Debug.Recruit"` — checks *Taking Independence* (`Min02` stage `1000`) and
  logs/prints ownership status of every settlement in `roads.json`.
- `cgf "DPLC:Debug.DumpWorkshops"` — writes every `WorkshopParentScript` workshop as
  a `WS|...` line into `DPLC.log`.

**War layer & round-based battles**
- `cgf "DPLC:Debug.War"` — displays `WarReport()` (reserves, kits/supplies, sectors,
  settlement status).
- `cgf "DPLC:Debug.Troops" [minutemen] [synths]` (defaults `30.0`, `0.0`) — injects
  troops directly into the reserve pools for testing.
- `cgf "DPLC:Debug.Garrison" [zone] [troops]` (defaults `"corvega"`, `5.0`) — moves
  soldiers from the reserve into a held sector.
- `cgf "DPLC:Debug.ClearLair" [lair] [decisive]` (defaults `"corvega_lair"`, `false`) —
  marks a lair cleared (`1`/`true` forces a Gunner rout instead of orderly fallback).
- `cgf "DPLC:Debug.Attack" [lair]` (default `"corvega_lair"`) — triggers a respawn
  counterattack on a held lair's sector.
- `cgf "DPLC:Debug.Sweep" [lair]` / `cgf "DPLC:Debug.ArmSweep" [lair]` — checks/runs or
  re-arms the automatic lair sweep on an assault-taken lair (needs `DPLC.esp` location
  context).
- `cgf "DPLC:Debug.Assault" <zone> [minutemen] [plan]` (defaults `10.0`, `1` Flank) —
  orders a sector assault.
- `cgf "DPLC:Debug.Raid" <zone> [minutemen] [plan]` (defaults `6.0`, `4` Hit and run) —
  orders a supply raid against an enemy army sector.
- `cgf "DPLC:Debug.Spoil" <zone> [minutemen]` (defaults `8.0`) — launches a spoiling
  attack against a sector preparing to attack us.
- `cgf "DPLC:Debug.Plan" [battle] [plan]` (defaults `0` = latest battle, `1` Flank) —
  orders a mid-battle plan change (`0 Frontal`, `1 Flank`, `2 Encircle`, `3 Ambush`,
  `4 Hit and run`, `5 Feigned retreat`, `6 Night raid`, `7 Barrage`, `8 Siege`).
- `cgf "DPLC:Debug.Retreat" [battle]` (default `0` = latest battle) — orders an active
  battle to withdraw.
- `cgf "DPLC:Debug.Commander" [id]` (default `1`; `0 none`, `1 Preston`, `2 Ronnie`) —
  sets the active field commander and prints wounded status.
- `cgf "DPLC:Debug.Battles"` — displays `BattleReport()`.

**Settlements & uprisings**
- `cgf "DPLC:Debug.SettlementAttack" [node]` (default `"sanctuary"`) — triggers an
  enemy attack on an owned settlement (opens Defend/Withdraw menu with `DPLC.esp`).
- `cgf "DPLC:Debug.Occupy" [node]` (default `"sanctuary"`) — immediately occupies a
  settlement (`AttackSettlement` + `WithdrawSettlement`) to test liberation/uprisings.
- `cgf "DPLC:Debug.Liberate" [node] [minutemen] [plan]` (defaults `"sanctuary"`,
  `10.0`, `1`) — orders a liberation assault on an occupied settlement.
- `cgf "DPLC:Debug.Uprising" [node]` (default `"sanctuary"`) — triggers an immediate
  settler uprising battle in an occupied settlement.
- `cgf "DPLC:Debug.SettlementGarrison" [node] [troops]` (defaults `"sanctuary"`,
  `5.0`) — assigns Minutemen from the pool to defend a settlement.

**Checkpoints, enemy posts & authoring**
- `cgf "DPLC:Debug.EnemyPost" <node> [faction] [tier]` (defaults `"gunners"`, `-1` auto
  tier) — spawns an enemy checkpoint at a non-settlement/non-lair road node.
- `cgf "DPLC:Debug.Scuttle" <node>` — scuttles our checkpoint at `<node>` and returns
  its garrison to the pool.
- `cgf "DPLC:Debug.CheckpointSet"` (needs `DPLC.esp`) — reloads `Data/DPLC/*.json`
  (`ReloadData`) and respawns the nearest 3D checkpoint set.
- `cgf "DPLC:Debug.Mark" [id]` (default `"spot"`) — logs `MARK|<id>|x|y|z|world|cell|facing`
  to `DPLC.log` for capturing road coordinates and headings.
- `cgf "DPLC:Debug.SitePiece" <form>` — logs a curated `"pieces"` entry offset from
  the nearest `sites.json` marker within `6000` units.

---

## Level 3 — Full in-game testing (with `DPLC.esp`)

Follow `notes/CK_SETUP.md` / `papyrus/README.md` or install the `--full` archive, then
verify each system in game:

### Logistics, crates & dynamic SOS hold
- [ ] **Convoy Crate & escorts:** Build a Convoy Crate in workshop mode, pack cargo,
      configure Minutemen/Settlers/`Escort gear`, cycle destination, dispatch, and
      verify cargo arrives in the destination workbench.
- [ ] **Dynamic SOS hold (`docs/SOS_HOLD_TIME.md`):** Trigger an ambush near the player
      and another across the Commonwealth (or while indoors); verify SOS hold time
      scales dynamically with travel distance and escort win chance (`[0.5, 12.0]` h;
      `sosUnknownTravelHours = 2.0` indoors), and ambushes resolved inside a 24h sleep
      report silently without flashing a stale SOS objective.
- [ ] **3D ambush & `LootLedger`:** Reach an active SOS marker (red flare visible in
      range); verify attackers and escort spawn, victory resumes the convoy, and losing
      it transfers stolen gear to the attacking faction's lair NPCs and boss container.

### Tiered checkpoint convoy pipeline & biomes
- [ ] **Holotape `Establish checkpoint here` (`DPLC:HoloMenu.Run(0, 4)` -> `HoloCheckpointHere`):**
      Stand on a Commonwealth road and run the holotape item; verify `DPLC_CheckpointMenu`
      offers tier selection (`Small post`, `Fortified post`, `Bunker`, with overrun
      warning if below advised danger), pulls pooled components from nearby owned
      settlements, and dispatches an interceptable **construction convoy** (no free
      off-road instant placement).
- [ ] **Construction & biome kits:** Watch `[BUILD]` stage (`checkpointBuildHours = 6` h,
      with Brahmin) transition to built; test nodes in `rural`, `highway`, `urban`, and
      `town` biomes and confirm 3D barricades/guard towers fit road widths clear of
      vanilla precombined objects.
- [ ] **Automatic & enemy posts:** Toggle Automatic checkpoints ON; verify quiet posts
      mothball (`[IDLE]`) after `autoCheckpointQuietDays` (`7` days) and enemy posts
      (`Debug.EnemyPost`) convert to ours when cleared in 3D or via `Post` orders.

### War map, battles, nerve/mercy/fear & `MinArtillery` network
- [ ] **Command Window (`F10`) & War Map:** Open via `F10` (`menuKey`) or holotape
      Orders/Battles; send `Assault`, `Raid`, `Feint`, `Liberate`, and `Enemy post`
      orders, observe marching arrows and 3D road columns, change battle plans mid-fight,
      and verify `DPLC_RunOff` retreat/rout and `DPLC_HoldBarricade` settlement uprisings.
- [ ] **Lair & zone sweeps:** Take a lair or sector by ordered assault, walk in, and
      confirm generic enemies are cleanly swept (`SweepNow` / `CheckZoneSweeps`) without
      crashing on ghouls or furniture ambushes.
- [ ] **Nerve, mercy & fear POW internment:** Fight Gunners, raiders, and super mutants/ghouls;
      confirm Gunners execute orderly withdrawals and never surrender or take prisoners,
      raiders break unevenly by nerve (`Confidence`) and mercy/fear reputation, mindless/zealot
      factions fight to the death, and humane Minutemen POW internment grants parole/exchange
      rather than forced site labor (`captiveLabour = 0.0`).
- [ ] **Per-settlement `MinArtillery` & Castle Arsenal:** Complete *Old Guns* and build
      vanilla artillery at multiple settlements; verify Barrage picks the nearest ready
      battery in range, batteries track local shells (1/12 h self-prod, cap 3) plus
      interceptable ammo runs from The Castle Arsenal (1/4 h, cap 10; optional
      `donateCastleShell` steel/lead/oil), and losing The Castle halts arsenal output,
      cuts recruiting 25%, and lets Gunners/hostile BoS fire Castle shells.
- [ ] **NCR claim-without-hold & encirclement:** Verify the War Map separates solid held
      ground + safe blue roads from pale `"Claimed, not held"` influence; confirm
      cleared empty sites stay vacant without passive influence auto-flipping until
      forces physically enter (`occupyVacant`, enemy attack/warband, or respawn); cut a
      sector off by road and verify encirclement attrition and `Break out`.

### Fog of war & disguised sites
- [ ] **Map fog of war (`"?"` & dashed grey roads):** On a fresh or fogged playthrough,
      open the War Map (`F10` -> `M`) and verify undiscovered places outside checkpoint
      (`8000`) / watchtower (`SiteRole::Watch`, `20000`) `intelRings` hide their faction
      under dark hatched `"?"` with dashed grey roads while simulation ambushes remain active.
- [ ] **Discovery & intel reveal:** Walk up to a hidden site until its vanilla map marker
      discovers (`IsMapMarkerVisible()`, synced by `ScanMapMarkers()` -> `SetSitesSeen`),
      cover it with a friendly checkpoint or `Watch` site, or trigger a battle/ambush/Spy
      Recon (`intelDays = 3`) there; verify the site reveals cleanly on the War Map and
      tactical force estimates tighten, and verify revealed state survives save/reload.
- [ ] **Disguised site — *Thicket Excavations*:** Before completing *Pull the Plug*
      (while Sully Mathis is non-hostile), verify *Thicket Excavations* displays its
      neutral cover identity (`coverName` / `coverFaction`) instead of red raider territory;
      complete *Pull the Plug*, wait ~1 game day until Sully's gang turns hostile, and
      verify the site drops its disguise (`revealDisguisedSite`) and reveals as raiders.
- [ ] **Disguised site — *East Boston Preparatory School*:** Before triggering Zeller's
      gang, verify *East Boston Preparatory School* displays its neutral cover
      (`"East Boston Prep: Traders Welcome!"`) on the War Map while nearby roads carry
      elevated lure ambush risk; trigger combat there (get fired on), receive
      Kessler's *Prep School* quest, or lose a nearby convoy, and verify it reveals as
      raiders with gang-size raid range.

### Synth integration & stability
- [ ] **Director's army:** Complete *Nuclear Family* and verify `Minutemen / Synths / Mixed`
      orders, 10-synth teleport cap + 24h cooldown (reverting to road marches if the
      Institute is destroyed), `moraleMixedPenalty`, settler fear recruiting penalties,
      and enemy counter-adaptation.
- [ ] **Sleep, reload & uninstall:** Sleep 24h without event spam or freezes; save, quit,
      and reload mid-ambush; run Shutdown, save, remove the mod, and confirm clean load.

---

## What to send back when something breaks

- `Documents/My Games/Fallout4/F4SE/DPLC.log` (and `DPLC-1.log` if restarted)
- `Documents/My Games/Fallout4/Logs/Script/Papyrus.0.log` (`bEnableLogging=1` and
  `bEnableTrace=1` under `[Papyrus]` in `Fallout4Custom.ini`)
- Crash log (Buffout 4 / Crash Logger) if Fallout 4 crashed
- Game version (current build targets Anniversary Edition `1.11.x` only) and which step failed

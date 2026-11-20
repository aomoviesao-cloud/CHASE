# Dynamic Faction Patrol & Logistics Commander — Design

Working codename: **DPLC**. In-game program name: **C.H.A.S.E.** (Convoy Handling And
Supply Execution), the pre-war field manual written by Gen. Constantine Chase during
the Alaskan War.

This document covers the architecture, the active logistics and territory-war
systems, and the v25 rework specifications in `core/include/`, `notes/PHASE2_DESIGN.md`,
and `docs/SOS_HOLD_TIME.md`, distinguishing implemented behavior from queued work.

---

## 1. Goals and non-goals

**Goals**
- Supply and armies move along real Commonwealth roads, not straight lines. Distance,
  road grade, and danger matter.
- Caravans carry real cargo with physical weight limits. Losses are physical: raided
  weapons and armor end up equipped by lair NPCs or in boss chests (`LootLedger`).
- The player shapes the network with tiered, biome-matched checkpoints built via
  pooled construction convoys on bridges, crossroads, and roadsides.
- Zero save bloat: the strategic simulation lives in C++ memory and the F4SE
  co-save (`kSaveVersion = 25`), not in persistent Papyrus actor references.
- Safe to uninstall mid-playthrough; never override vanilla records in `DPLC.esp`.

**UI & scope**
- **Implemented:** C.H.A.S.E. Holotape (`DPLC_ChaseHolotape`, routed via
  `DPLC:HoloMenu.Run` -> `DPLC:Controller.HoloRun`), message-box fallbacks, **Scaleform
  Command Window & War Map** (`Interface/DPLCMenu.swf`, built on the game's supply-line
  menu and opened via holotape Orders/Battles or `menuKey`, default `F10`).
- **Queued / later phases:** Interior player-led assaults (4-6 followers through load
  doors), per-base flank/rally markers, occupation Packages B-D (doctrine radio
  reinforcement waves, 3D occupation set dressing, BoS/Minutemen vertibirds), dynamic
  quest-fact enemy commanders (replacing fixed `attackPerDay`), full unrest/revolution
  expansions, creeping barrage, and DLC regions (Rust Devils, Nuka-World, Far Harbor).

---

## 2. Architecture

```
+------------------------------------------------------------------------+
| core/ (pure C++20, no game headers)                                    |
|   RoadGraph · ThreatMap · LogisticsSim (sim + war2..war5) · Battle     |
|   Placement · Sites · Report · Config · Serializer                     |
|   -> compiled and unit-tested outside the game                         |
+----------------------------------^-------------------------------------+
                                   | plain structs / ids
+----------------------------------┴-------------------------------------+
| plugin/ (F4SE DLL, CommonLibF4, AE 1.11.x first)                       |
|   co-save hooks ('MAIN') · DPLC:Plugin natives · Data/DPLC/*.json      |
+----------------------------------^-------------------------------------+
                                   | native calls + polled events
+----------------------------------┴-------------------------------------+
| papyrus/ (.psc) & ui/ (DPLCMenu.swf)                                   |
|   DPLC:Controller (quest loop, SOS/3D battles, 3D sets, War Map feed)  |
|   DPLC:ConvoyCrate · DPLC:HoloMenu · DPLC:Terminal · DPLC:Debug        |
+------------------------------------------------------------------------+
```

Why this split:
- **Core testable without the game:** All routing, attrition, ambush, battle-round,
  checkpoint placement, province/influence, and save-migration rules run in `core/tests`
  and `dplc_cli`.
- **Papyrus never loops over the whole network:** `DPLC:Controller` polls game time,
  drains `SimEvent` queues, manages 3D spawns near the player (always calling `Delete()`
  afterward), and scans map-marker/location state in batched arrays.
- **Game-version independence:** Only `plugin/` touches game memory through CommonLibF4
  and Address Library. The active build targets Anniversary Edition (1.11.x); Old-Gen
  (1.10.163) and Next-Gen (1.10.980+) builds follow later.

### Time model

Simulation time advances in **game hours**. `DPLC:Controller` feeds `GameDaysPassed`
via `DPLC:Plugin.Advance(Utility.GetCurrentGameTime())` -> `LogisticsSim::advanceTo`
(converting days to hours). Large time jumps (waiting, sleeping, fast travel) split
into `maxStepHours` (`0.25` h) sub-steps so sleeping 24h matches playing 24h.

### Determinism

All randomness passes through one seeded `SplitMix64` RNG stored in the co-save. Same
save + same inputs = reproducible outcomes.

---

## 3. Data model (`Data/DPLC/*.json`)

Runtime loads 10 JSON files from `Data/DPLC/`:

| File | Purpose |
|---|---|
| `roads.json` | 79 nodes, 106 edges (`junction`, `bridge`, `settlement`, `site`, `lair`; real marker coordinates + `DPLC:Debug.Mark` coords, `z`, `heading`, `biome`, `form`, `location`, `zone`) |
| `zones.json` | 66 sectors (`id`, `faction`, `center`, `radius`, `strength`, `location`, `clear` mode, `skipWith` mod gates) |
| `sites.json` | 312 Commonwealth locations (`id`, `name`, `pos`, `z`, `role`, `biome`, `marker`, `kind`, `location`, `native`, outdoor `people` points, `folk` `[outdoors, inside]`, optional `disguised` cover & curated `pieces`) |
| `wild.json` | Stray outdoor creature clusters (`ghouls`, `mirelurks`, `deathclaws`) without a nearby home site |
| `footholds.json` | External Minutemen camps (e.g. You and What Army 2 waystations) gated by enable markers |
| `road_paths.json` | Polyline geometry along real Commonwealth roads for War Map rendering and road danger sampling |
| `road_pieces.json` | Vanilla road-surface static FormIDs used when fitting 3D checkpoint sets to asphalt |
| `site_refs.json` | Precombined vanilla static obstacles & road segments around road nodes (`tools/esm/site_refs.py`) |
| `names.json` | First/last name pool for the persistent notable soldier & agent roster |
| `balance.json` | All simulation multipliers, combat/nerve/artillery tunables, doctrines, and biome checkpoint layouts |

### 3.1 Road graph & chokepoints

Edges carry road surface speed (`highway`, `street`, `dirt`, `rubble`). Articulation
points of the graph identify structural chokepoints. Nodes added in play for roadside
checkpoints (`addRoadside`) are persisted at the front of the co-save before any
caravan, battle, or checkpoint references them.

### 3.2 Threat

Edge threat samples endpoints and midpoint against active sectors (`zones.json`,
falloff `1.0` inside 50% radius -> `0.0` at perimeter), adds enemy road posts
(`enemyPostThreat * strength`), applies `routeMemory` and creature `nightMult`, and
subtracts friendly checkpoint cover within `checkpointRange` (`8192` units), clamped to
`[0, 5]` (the **C.H.A.S.E. Threat Index**). Outdoor hostile `people` (`placeDangerAt`)
also color nearby roads and prevent unsafe roads from appearing blue on the War Map.

### 3.3 Cargo and carriers

| Category | Base weight |
|---|---|
| Ammo | 0.1 per round |
| Weapons | 10 |
| Armor | 15 |
| Aid | 1 |
| Materials | 5 |

- **Carriers:** **Brahmin only** (`capacity: 250`, `speedMult: 1.0`, `armor: 1.0`).
  Automatron robot carriers were dropped in Phase 2 (`DPLC:ConvoyCrate` supports Brahmin
  only; `CarrierKind::Robot` remains only as an unused legacy enum/struct entry).

### 3.4 Convoy and army lifecycle

- **Cargo & construction convoys:** `EnRoute` -> `Delivered` (full/partial, or
  `CheckpointBuilding` for construction convoys), `Cancelled`, or `UnderAttack` ->
  `Repelled` / `Raided` (cargo -> `LootLedger` at lair or roadside bag) / `Relieved` (3D).
- **Armies on the march (`startMarch`):** Orders dispatch marching columns from the
  nearest owned settlement along roads (`MarchArrived` starts the round-based `Battle`,
  or `takeBattle3D` when the player is within 4500 units).

---

## 4. Logistics, checkpoints & combat rules

### Attrition, ambush & dynamic SOS hold time

- **Attrition:** Each hour on threat `t` drops `attritionPerHour[t]` of each cargo stack
  (defaults `[0, 0.002, 0.01, 0.03, 0.06, 0.12]`). Armies on the march also take
  attrition (`marchAttrition`).
- **Ambush & dynamic SOS hold (`docs/SOS_HOLD_TIME.md`):** Entering/crossing hostile
  edges rolls `ambushPerHour[t]` (`[0, 0.01, 0.04, 0.10, 0.20, 0.35]`, scaled by
  `routeMemory`, `bosPatrolCover`, `railroadIntel`, and night multipliers).
  When an SOS fires, `DPLC:Controller` reports the player's distance to the ambush via
  `SetSOSDistance`, replacing the Phase 1 static hold formula with dynamic travel time:

```
travel = max(distance * sosPathFactor / sosRunSpeed,
             distance / sosWalkSpeed) * timescale / 3600
hold   = clamp(travel * sosHoldMargin * (1 + winChance), minHoldHours, maxHoldHours)
```

Defaults: `sosRunSpeed = 373` (run), `sosWalkSpeed = 92.6` (fast-travel clock speed),
`sosPathFactor = 1.4`, `sosHoldMargin = 1.1`, `[minHoldHours, maxHoldHours] = [0.5, 12.0]`
hours, and `sosUnknownTravelHours = 2.0` when indoors (`distance < 0`). `baseHoldHours`
(`1.0`) applies only during the initial tick before distance is reported. Ambushes that
both begin and resolve within a single simulated time skip are reported without flashing
a 3D SOS objective.

### Escorts

Escorts draw from the Minutemen reserve (after *Taking Independence* stage 1000), the
Institute synth pool (after *Nuclear Family*), unnamed settlement guards, and optional
items inside `Escort gear` (`DPLC_EscortLocker`). Power scales with player level,
Minutemen milestone progress, and capped gear (`escortGearCap = 15`), multiplied by
`moraleFactor(morale)` (`0.75 + 0.5 * morale / 100`). Mixing Minutemen and synths
incurs `moraleMixedPenalty` (`25`); escorts routed below `routMorale` (`35`) flee.

### Checkpoints (biome/town tiered convoy pipeline)

Instant free placement (`DPLC:Terminal.EstablishCheckpointHere()`) is superseded by the
**road/junction construction-convoy pipeline** (`DPLC:HoloMenu.Run(0, 4)` ->
`HoloCheckpointHere()`):
1. **Roadside / site selection:** Outdoors in the Commonwealth (`0x3C`),
   `DPLC:Plugin.RoadsideSite(TickX, TickY)` snaps to an existing node within
   `roadsideGap` (`1500`) or creates a roadside node within `roadsideReach` (`900`) of
   a road. `DPLC_CheckpointMenu` presents the danger-advised tier (`Small post`,
   `Fortified post`, `Bunker`), or lets the player downsize/upsize with an overrun
   warning. (`DPLC:Terminal.EstablishCheckpointHere()` remains only as a legacy
   off-road fallback still gated to road nodes within `3000` units plus materials and
   troops; there is no free off-road placement.)
2. **Pooled materials & construction convoy:** Components (`c_Wood`, `c_Steel`,
   `c_Concrete`, etc.) are drawn from up to 5 nearest owned settlements
   (`CheckpointSuppliers`). Soldiers leave the reserve and march with a scrap-laden
   construction convoy (`DispatchBuild`) that can be ambushed en route. On arrival, the
   site enters `[BUILD]` for `checkpointBuildHours` (`6` h) before becoming active.
3. **Biome/town kits:** Nodes and sites carry a `Biome` (`rural`, `highway`, `urban`,
   `town`) matched against `checkpointBiomes` (`tierForBiome`), selecting road widths,
   guard/Brahmin spots, and barricade/tower layouts while avoiding vanilla precombined
   statics (`site_refs.json`, `planCheckpointSet`).
4. **Automatic & enemy posts:** Optional `autoCheckpoints` use the same pooled convoy
   pipeline and mothball (`CheckpointMothballed`, returning troops) after
   `autoCheckpointQuietDays` (`7` days) of zero pre-cover danger. Organized enemies
   (Gunners) also build and fortify their own posts (`enemyPostPerDay`).

---

## 5. War layer, nerve, artillery network, territory & fog of war

### Battles in rounds, doctrine & supply

- **Operations & plans:** `Assault`, `Raid`, `Liberation`, `Post` (enemy checkpoint),
  and `Diversion` (feint). Plans (`Frontal`, `Flank`, `Encircle`, `Ambush`,
  `Hit & Run`, `Feigned Retreat`, `Night Raid`, `Barrage`, `Siege`) fight in 1-hour
  rounds (`Battle`), subject to radio `commandDelayHours` (`0.5` h, instant in 3D),
  `homeRange` (`8192`) supply reach (`outOfSupply = 0.6`), field commanders (Preston
  Garvey, Ronnie Shaw; wounded `commanderWoundDays = 3`, never killed), and enemy
  `planMemory` / `routeMemory` adaptation.
- **3D engagement & withdrawal:** Battles near the player enter 3D (`takeBattle3D` /
  `resolveBattle3D`, capped by `battle3DMax = 12` per side), using `DPLC_RunOff` AI
  packages for clean routs/withdrawals and `DPLC_HoldBarricade` for settlement uprisings.
- **Sectors, settlements & sweeps:** Cleared sectors can be taken directly or become
  no man's land until occupied/respawned (`zoneClearMethod`: lair node, Location flag,
  area scan, or never). Assault-taken sectors and held settlements execute automatic
  `SweepNow` / `CheckZoneSweeps` cleanups (`KillAll`, safely disabling feral ghouls,
  creatures, and ambush-furniture actors). Owned frontline settlements face attacks and
  temporary system-level occupation (`<Name> - OCCUPIED`) without breaking workshop
  ownership for SS2/WATM.

### Nerve, mercy & fear POW internment (replacing forced captive labor)

- **Forced captive labor is deprecated (`captiveLabour = 0.0`).** Humane Minutemen
  POW internment feeds **parole/exchange (`captiveSwapRate = 0.25`,
  `captiveJoinShare = 0.15`)** and intel rather than forced site labor.
- **Nerve & doctrine (`balance.hpp` `noRout`, `noSurrender`, `noPrisoners`):**
  - Individual nerve builds on the actor's `Confidence` AV (`+-1` randomized, Gunner
    leader `+1`), health, leader loss, nearby fallen comrades, encirclement, and two
    saved faction-reputation variables: **our mercy (`mercy_`)** (`mercyGainPerDay`,
    penalized by `mercyDropOnKill`) and **enemy fear of us (`fearOfUs_`)**
    (`fearGainPerWin`, `fearGainPerTake`, `fearDecayPerDay`).
  - **Gunners** (`noSurrender`, `noPrisoners`): disciplined mercenaries who never
    surrender (or only under extreme cowardly/wounded/trapped + high-mercy edge cases)
    and take no prisoners, executing orderly withdrawals instead.
  - **Raiders** break or surrender unpredictably; **The Forged** are fanatical;
    **super mutants, feral ghouls, mirelurks, deathclaws, critters, Children of Atom
    (`cultists`), synths, and machines** (`noRout`, `noSurrender`) fight to the death.
  - **Minutemen capture outcomes:** Soldiers never surrender to Gunners; raiders hold
    captives at their sector (freed on liberation); super mutants drag beaten soldiers
    and convoy escorts back to camp (recoverable within days, boosting morale).

### Commonwealth `MinArtillery` battery network & Castle arsenal

- **Replaces single-Castle 20k steel (`artilleryNode: "castle"`):**
  - **Settlement war industry:** Owned, unoccupied, unattacked settlements produce
    daily war supplies in simulation (by population and happiness, taking nothing from
    player workbenches) and move them to The Castle via convoys.
  - **The Castle Arsenal:** Converts war production into shells (~1 shell per 4 h,
    capacity `10`). Optional player material donations (`donateCastleShell`: `4 steel`
    `0x000731A4` + `2 lead` `0x000AEC63` + `1 oil` `0x001BF732` per shell) accelerate
    production but are never required.
  - **Per-settlement `MinArtillery` batteries (`ArtilleryBattery`):** After *Old Guns*,
    every owned, unoccupied settlement listed in vanilla quest `MinArtillery`'s
    `ArtilleryLocations` operates as a battery with its own range, reload timer (shared
    with vanilla artillery smoke grenades), and local shell reserve (~1 per 12 h
    self-production, cap `3`), replenished from The Castle by interceptable
    **ammo-run convoys**. `Barrage` selects the **nearest battery in range with shells**
    (`selectArtilleryBattery`).
  - **Losing The Castle:** Silences Castle guns, halts the arsenal and ammo runs, drops
    Minutemen recruiting by 25%, and lets Gunners or hostile Brotherhood turn captured
    and self-produced shells (up to 3) against Minutemen battles/convoys in range (half
    power without spotters).

### NCR-style claim-without-hold influence vs site ownership

- **Two-tier map semantics:** Solid color denotes **held ground** (owned settlements,
  manned posts, held sectors, outdoor actor positions) plus safe blue roads; pale wash
  denotes **claim only** (`"Claimed, not held"`).
- **No passive influence flipping:** The legacy v23 `siteRetakeDays` / `SiteTaken`
  auto-flip (`war5.cpp::stepV23`) is superseded by the NCR claim model: claims never
  flip empty sites. An empty or cleared place changes hands **only when forces enter
  it** (ordered Minutemen `occupyVacant` / clearing party, enemy army attack or super
  mutant warband march, or game respawn).
- **Armies vs raiders & super mutants:** Only organized armies (Minutemen, Gunners,
  Brotherhood, Institute) project claims and spawn occasional 3D road patrols in claimed
  ground (with 3D deaths deducted in sim). Raiders (`relief: 0`, refill only on
  respawn) and super mutants (expanding via interceptable warband marches, caging
  captives, and placing roadside gore bags in 3D) project **no claims**; instead, thin
  red raid-range roads around camps scale by **total real head count (interior +
  exterior)**.
- **Encirclement:** Army pockets cut off by road from settlements/sister sectors suffer
  daily attrition (`encircleLossPerDay = 0.05`) and may surrender or attempt `BreakOut`.

### Fog of war & disguised sites

- **Tactical fog (`fogOfWar = 0.4`):** Enemy strength estimates carry fog error unless
  narrowed by friendly checkpoints (`intelRange = 8000`), `SiteRole::Watch` towers
  (`siteWatchRange = 20000`), or Spy Recon (`intelDays = 3`).
- **Strategic map fog (`knownSites_`, `revealSite`, `SetSitesSeen`):** A site is known
  when (a) its vanilla map marker is discovered (`IsMapMarkerVisible()`), (b) it lies
  inside lookout/checkpoint `intelRings`, or (c) an event occurs there (ambush, battle,
  radio/spy report). Unknown sites render as dark hatched `"?"` with dashed grey roads,
  while simulation danger remains active.
- **Disguised sites (`Site::disguised`, `coverName`, `coverFaction`, `revealDisguisedSite`):**
  Sites hand-flagged in `sites.json` show their neutral cover identity on the map until
  triggered, while the simulation runs their real faction/ambush rates underneath (e.g.,
  *Thicket Excavations* stays neutral until *Pull the Plug* completes and Sully Mathis
  is hostile; *East Boston Preparatory School* shows `"East Boston Prep: Traders Welcome!"`
  neutral cover until the player is shot at there, takes Kessler's *Prep School* quest,
  or loses a nearby convoy).

### Quest factions & "The Director's Army" (synth integration)

- Friendly Brotherhood patrols reduce highway ambushes (`bosPatrolCover = 0.4`);
  friendly Railroad intel reduces all ambushes (`railroadIntel = 0.25`); hostile
  Institute triggers global synth raids (`synthRaidPerDay = 0.05`); destroyed
  Brotherhood/Institute fade as remnants (`remnantDecayPerDay`).
- Being Institute Director (*Nuclear Family*) unlocks **Minutemen / Synths / Mixed**
  orders (`maxOrderSynths`, `synthTeleportCap = 10` per order with
  `synthTeleportCooldownHours = 24` h and no mid-battle reinforcement; surviving synths
  march roads normally if the Institute is destroyed). Settler fear lowers Minutemen
  recruiting (`directorRecruitPenalty = 0.20` plus `synthFearPerBattle = 0.10` per
  nearby synth battle fading over `synthFearDecayDays = 7`), while enemies build
  `synthCounter` resistance (`synthCounterGain = 0.15`, max `0.45`).

---

## 6. Save format

F4SE co-save record `DPLC` (`kSaveMagic = 0x434C5044`), versioned binary stream
currently targeting **`kSaveVersion = 25`** (backward-compatible migrations from v1+;
newer save versions are cleanly rejected and logged without crashing). Nodes and zones
serialize by stable string ID; runtime roadside nodes serialize first.

**Uninstall safety:** No persistent references are leaked by the core. Pool markers and
3D spawns are cleaned up on shutdown/despawn. To uninstall cleanly: run Shutdown in the
menu, save, and remove the mod.

---

## 7. Compatibility

| Mod | Approach |
|---|---|
| Unofficial Fallout 4 Patch | No vanilla record overrides in `DPLC.esp`. |
| We Are The Minutemen | Detected at runtime (`Game.IsPluginInstalled`) to avoid duplicate patrol clutter. |
| You and What Army 2 | Detected at runtime; `footholds.json` tracks active waystations via enable markers. |
| Sim Settlements 2 | Workshop ownership never altered during occupation; sector gates (`skipWith`) skip conflicting bases (e.g. Gunners Plaza). |
| Addictol | Stability/engine plugin; DPLC avoids overlapping hooks. |

Rule: **never edit vanilla records when a runtime check can do the job.**

---

## 8. Configuration & testing

- Tunables and layouts live in `Data/DPLC/*.json` (`balance.json`, `roads.json`,
  `zones.json`, `sites.json`, etc.).
- Unit tests (`core/tests/tests.cpp`) and `dplc_cli` validate simulation rules and data
  integrity outside Fallout 4; see `docs/TESTING.md` for Levels 0-3 and `DPLC:Debug`
  console commands.
- Runtime log: `Documents/My Games/Fallout4/F4SE/DPLC.log` (rotating `DPLC-1..3.log`).

# Dynamic Faction Patrol & Logistics Commander — Design

Working codename: **DPLC**. In-game program name: **C.H.A.S.E.** (Convoy Handling And
Supply Execution), the field manual written by Gen. Constantine Chase during the
Alaskan War.

This document covers the overall architecture and the **Phase 1** scope in detail.
Later phases are listed at the end so Phase 1 data structures leave room for them.

---

## 1. Goals and non-goals

**Goals**
- Supply moves along real roads, not straight lines. Distance and danger matter.
- Caravans carry real cargo with real weight limits. Losses are physical: raided
  weapons end up in the hands of the raiders who took them.
- The player shapes the network by placing checkpoints on bridges and crossroads.
- Zero save bloat: the strategic simulation lives in C++ memory and the F4SE
  co-save, not in Papyrus variables or persistent references.
- Safe to uninstall mid-playthrough.

**Non-goals for Phase 1**
- Squad templates, veterancy, full combat simulation, artillery, QRF, prisoners,
  remnant factions, Strategic Sites. (See section 9.)
- A Scaleform map UI. Phase 1 uses a RobCo terminal/holotape menu.

## 2. Architecture

```
┌────────────────────────────────────────────────────────────────┐
│ core/ (pure C++20, no game headers)                            │
│   RoadGraph · ThreatMap · Pathfinder · Cargo · Caravan         │
│   LogisticsSim (tick) · EventQueue · LootLedger · Serializer   │
│   → compiled and unit-tested on any platform                   │
└───────────────▲────────────────────────────────────────────────┘
                │ plain structs / ids
┌───────────────┴────────────────────────────────────────────────┐
│ plugin/ (F4SE DLL, CommonLibF4)                                │
│   co-save hooks · Papyrus native functions · game-time pump    │
│   form-id ↔ core-id mapping · reads Data/DPLC/*.json           │
└───────────────▲────────────────────────────────────────────────┘
                │ native calls + polled events
┌───────────────┴────────────────────────────────────────────────┐
│ papyrus/ (.psc)                                                │
│   DPLC:Controller (quest) · DPLC:Terminal (CHASE menu)         │
│   DPLC:SOSHandler (flares, messages, map markers)              │
│   DPLC:LootApplier (equip raided gear on lair NPCs)            │
└────────────────────────────────────────────────────────────────┘
```

Why this split:
- **The core is testable without the game.** Every rule (attrition, ambush odds,
  routing) is verified by unit tests in CI before anyone launches Fallout 4.
- **Papyrus never loops over the network.** Papyrus only reacts to a small number
  of events (an SOS, a delivery, a raid) and does in-world things C++ shouldn't.
- **Game-version independence.** Only `plugin/` touches game memory, through
  CommonLibF4 + Address Library. The first build targets Anniversary Edition
  (1.11.x); Old-Gen (1.10.163) and Next-Gen (1.10.980+) builds follow later.

### Time model

The simulation advances in **game hours**, not real seconds. The plugin reads
`GameDaysPassed` each time Papyrus pumps it (every few real seconds via a single
timer, or on load / after waiting/sleeping/fast travel) and calls
`LogisticsSim::advance(deltaHours)`. Large deltas (sleeping 24h) are split into
fixed sub-steps so results don't depend on how the player passes time.

### Determinism

All randomness goes through one seeded RNG (`SplitMix64`) stored in the save.
Same save + same inputs = same outcome. This makes bug reports reproducible.

## 3. Data model

### 3.1 Road graph (`Data/DPLC/roads.json`)

| Field | Meaning |
|---|---|
| `nodes[].id` | stable string id, e.g. `"bridge_lexington_n"` |
| `nodes[].kind` | `junction`, `bridge`, `settlement`, `site`, `lair` |
| `nodes[].pos` | world-space `[x, y]` in the Commonwealth worldspace |
| `nodes[].form` | optional `"Plugin.esm|0xFORMID"` (settlement workshop, lair location) |
| `edges[].a`,`b` | node ids, roads are two-way |
| `edges[].road` | `highway`, `street`, `dirt`, `rubble` — speed multiplier |
| `edges[].length` | optional; defaults to straight distance between nodes |

**Coordinates must be captured in-game** (`player.getpos x` / `getpos y` at each
junction). The shipped file currently contains placeholder positions and is marked
as such. `tools/` will get a helper that turns a console log into nodes.

Chokepoints are not a special type: a bridge node whose removal disconnects the
graph *is* a chokepoint. The core can report articulation points so the terminal
can tell the player "This bridge is the only link to Starlight Drive-In."

### 3.2 Threat

Hostile **influence zones** (`Data/DPLC/zones.json`): faction, center, radius,
strength 0–5. Example: Gunners around Quincy, Raiders around Corvega.

Threat of an edge = sample its midpoint and both ends against every zone, take the
max, then subtract checkpoint cover:

```
raw    = max over zones of  strength * falloff(distance / radius)
cover  = sum over checkpoints within range of checkpoint.strength
threat = clamp(raw - cover, 0, 5)       // shown as the C.H.A.S.E. Threat Index
```

`falloff` is 1.0 inside 50% radius, linear to 0 at the edge.
Zone strength can drop when lairs are cleared (Phase 1: a Papyrus event on
location cleared lowers the matching zone; respawn restores it).

### 3.3 Cargo and carriers

| Category | Example base weight (per unit) |
|---|---|
| Ammo | 0.1 per round (abstracted in bundles of 50) |
| Weapons | 10 |
| Armor | 15 |
| Aid | 1 |
| Materials | 5 per bundle |

| Carrier | Capacity | Speed (map units/h) |
|---|---|---|
| Brahmin | 250 | 1.0× |
| Robot (Automatron, requires DLC) | 400 | 1.2× |

All numbers live in `Data/DPLC/balance.json` and are MCM-tunable.

### 3.4 Caravan lifecycle

```
Planned → EnRoute ─┬─→ Delivered (full or partial)
                   ├─→ UnderAttack ─┬─→ Repelled → EnRoute
                   │                ├─→ Raided  (cargo → LootLedger at lair)
                   │                └─→ Relieved (player arrived) → handled in 3D
                   └─→ Cancelled
```

## 4. Phase 1 rules

**Attrition.** For each hour on an edge with threat `t`, each cargo stack loses
`attritionPerHour[t]` fraction (pilferage, spoilage, small skirmishes). Defaults:
`[0, 0.002, 0.01, 0.03, 0.06, 0.12]`.

**Ambush.** Entering an edge rolls `ambushChance[t]` (defaults
`[0, 0.01, 0.04, 0.10, 0.20, 0.35]`). On ambush the caravan becomes
`UnderAttack` and an **SOS event** is emitted with position and expected hold
time. Hold time and win odds come from:

```
defense = escortPower + carrierArmor
attack  = zone.strength * attackPerStrength
pWin    = defense / (defense + attack)
hold    = baseHold * (defense / attack), clamped
```

`escortPower` is computed by the plugin from the actual weapons and armor the
player assigned to the escort (damage, DR) — this is the "survival depends on
the gear you distributed" requirement.

If the player does not arrive within `hold` game-hours, the fight resolves:
win → `Repelled` with some losses; lose → `Raided`.

**Raids.** Raided cargo is moved into the **LootLedger** under the nearest lair of
the attacking faction. When that lair's cell loads, `DPLC:LootApplier` equips
the actual weapons/armor on lair NPCs and puts the rest in the boss chest. Killing
them returns the gear. Ledger entries expire after N days (configurable) so
uncleared lairs don't accumulate forever.

**Checkpoints.** Player places a checkpoint on a bridge/junction node via the
terminal (costs materials + 2 assigned settlers or Minutemen). Each provides cover
to edges within its range. Phase 1 represents checkpoints in 3D with a small
pre-made static set (sandbags, flag, turret) enabled at that node.

## 5. Save format

F4SE co-save record `DPLC`, versioned. Layout written by `core/Serializer`:
header (magic, version) → RNG state → caravans → checkpoints → zone modifiers →
loot ledger → event queue. Loading an older version migrates; loading a newer
version refuses and logs (never crashes).

**Uninstall safety:** no persistent references are created by the core. Papyrus
objects use a fixed pool defined in the ESP. Uninstall steps: run "Shutdown" in
the terminal (disables pool refs, stops quest), save, remove mod.

## 6. Compatibility

| Mod | Approach |
|---|---|
| Unofficial Fallout 4 Patch | No vanilla record overrides in Phase 1 → nothing to conflict. |
| We Are Minutemen | Detected at runtime (`Game.IsPluginInstalled`). If present, WAM's patrols/garrisons count as escort and checkpoint strength instead of duplicating patrols. |
| You and What Army 2 | Detected at runtime; YAWA2 Minutemen units can be assigned as escorts. |
| Addictol | Engine-level/stability mod; DPLC does not hook the same engine functions. Still verify on real setups. |
| Sim Settlements 2 | Optional: SS2 settlements become supply nodes. Planned, not Phase 1. |

Rule: **never edit vanilla records when a runtime check can do the job.**
Patches, if ever needed, ship as separate optional ESPs.

## 7. Configuration

- `Data/DPLC/roads.json`, `zones.json`, `balance.json` — data, moddable.
- MCM page: enable/disable, difficulty multipliers, auto-logistics mode for
  players who don't want micromanagement, debug logging.

## 8. Testing strategy

- `core/tests` — unit tests run on every commit (Linux CI).
- In-game test checklist in `docs/TESTING.md` (to be written): console commands
  to spawn caravans, force ambushes, skip time.
- Logs: `Documents/My Games/Fallout4/F4SE/DPLC.log`.

## 9. Later phases (reserved in the data model)

2. Squad templates, persistent veterancy (soldier ids, ranks).
3. Full dual-layer combat simulation and 3D materialization.
4. Artillery network, QRF, morale/routing, prisoners.
5. War Room UI, enemy command bases and counter-offensives, Strategic Sites
   (capturable locations with selectable layouts), Defeated Faction Remnants
   (Institute evac vs. no-evac), Fog of War, named enemy commanders.

# Dynamic Faction Patrol & Logistics Commander (DPLC)

A Fallout 4 mod that turns supply lines into a real logistics war. Convoys travel
on actual roads, carry real cargo, get ambushed in dangerous territory, radio for
help — and if they fall, the raiders who took the cargo start using it.

In game the system is **C.H.A.S.E.** (*Convoy Handling And Supply Execution*), a
pre-war field manual written by Gen. Constantine Chase during the Alaskan War, who
would like you to know the acronym spelling his name is a coincidence.

> **Status: Phase 1 in development.** The simulation core is complete and
> unit-tested. The F4SE plugin and Papyrus scripts are written but have not yet
> been compiled or tested in game.

## Phase 1 features

- **Road network, not straight lines.** Convoys path-find over junctions, bridges
  and roads, and planners avoid dangerous roads when a detour is worth it.
- **Threat (C.H.A.S.E. Threat Index 0–5)** per road segment from hostile influence zones
  around places like Corvega, Lexington and Quincy.
- **Real cargo.** Ammo, weapons, armor, aid and materials with real weights and
  Brahmin / robot carry limits. Losses in transit on dangerous roads.
- **Ambush + SOS.** Map marker, red flare and radio call (green flare when the attack is beaten off); how long the convoy holds
  depends on the escort's real gear.
- **Raided gear is used against you.** Stolen weapons and armor show up equipped
  on the lair's residents. Kill them to get it back.
- **Checkpoints** on bridges and crossroads lower threat on nearby roads.
- **Save-safe.** The simulation lives in C++ and the F4SE co-save; no Papyrus
  arrays or persistent references piling up. Anniversary Edition (1.11.x) via
  Address Library; Old-Gen and Next-Gen builds planned.

## Repository layout

| Path | What |
|---|---|
| `core/` | Pure C++20 simulation (no game headers) + unit tests + `dplc_cli` |
| `plugin/` | F4SE DLL (CommonLibF4): co-save, Papyrus natives |
| `papyrus/` | `.psc` scripts and Creation Kit setup notes |
| `data/DPLC/` | `roads.json`, `zones.json`, `balance.json` (**positions are placeholders**) |
| `docs/` | Design document, C.H.A.S.E. terminal text |
| `assets/icons/` | Quest/HUD icons (SVG) |

## Build and test the core (any OS)

```bash
cmake -S core -B core/build
cmake --build core/build
./core/build/dplc_core_tests
./core/build/dplc_cli data/DPLC sanctuary castle 24
```

`dplc_cli` validates the data files, prints the terminal reports and simulates a
test convoy, so road and balance changes can be checked without launching the game.

Building the DLL: see [`plugin/README.md`](plugin/README.md).
Creation Kit setup: see [`papyrus/README.md`](papyrus/README.md).
Design: see [`docs/DESIGN.md`](docs/DESIGN.md).
Testing: see [`docs/TESTING.md`](docs/TESTING.md).

## Compatibility goals

Unofficial Fallout 4 Patch, We Are Minutemen, You and What Army 2, Addictol and
Sim Settlements 2 — by never editing vanilla records and detecting other mods at
runtime. See the design doc.

## Roadmap

1. **Phase 1 – Supply lines** (this) — roads, cargo, threat, ambush/SOS, raids, checkpoints
2. Squad templates and persistent veterancy
3. Dual-layer combat simulation (strategic grid ↔ 3D materialization)
4. Artillery network, QRF, morale, prisoners
5. War Room, enemy counter-offensives, Strategic Sites, Fog of War,
   named enemy commanders, Defeated Faction Remnants (Institute evac / no evac)

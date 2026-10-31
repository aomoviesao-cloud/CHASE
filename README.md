# Dynamic Faction Patrol & Logistics Commander (DPLC)

A Fallout 4 mod that turns supply lines into a real logistics war. Convoys travel
on actual roads, carry real cargo, get ambushed in dangerous territory, radio for
help — and if they fall, the raiders who took the cargo start using it. On top of
that runs a territorial war: the Minutemen take sectors, the enemy strikes back,
settlements fall and rise again.

In game the system is **C.H.A.S.E.** (*Convoy Handling And Supply Execution*), a
pre-war field manual written by Gen. Constantine Chase during the Alaskan War, who
would like you to know the acronym spelling his name is a coincidence.

> **Status: in development, playable for testing.** Phase 1 (supply lines) works
> in game; most of Phase 2 (the war) is built and being tested in game. Targets
> Fallout 4 Anniversary Edition 1.11.x with F4SE. Road positions are still
> placeholders, so the 3D parts (checkpoint sets, real map positions) come later.

## Features

### Supply lines (Phase 1)
- **Road network, not straight lines.** Convoys path-find over junctions, bridges
  and roads, and planners avoid dangerous roads when a detour is worth it.
- **Threat (C.H.A.S.E. Threat Index 0–5)** per road segment from hostile sectors.
- **Real cargo.** Ammo, weapons, armor, aid and materials with real weights and
  Brahmin / robot carry limits. Sent from a buildable **convoy crate** in any
  settlement; delivered into the destination's workbench.
- **Escorts** of Minutemen, synths or settlers, with morale.
- **Ambush + SOS.** Map marker, red flare and radio call (green flare when the
  attack is beaten off); how long the convoy holds depends on your distance and
  the escort's real gear.
- **Raided gear is used against you.** Stolen cargo goes to the lair that took it.
- **Checkpoints** on bridges and crossroads lower threat on nearby roads.

### The war (Phase 2)
- **Sectors** held until retaken, a frontline, and **faction doctrine** (raiders,
  gunners, super mutants fight differently). Quest factions (Brotherhood,
  Railroad, Institute) join or fade with the story.
- **Minutemen manpower** recruited from your settlements; garrisons; field
  commanders (Preston Garvey, Ronnie Shaw) and artillery after Old Guns.
- **Battles in rounds** with nine plans (flank, siege, barrage, night raid...);
  the enemy learns plans you overuse, and a familiar trick backfires.
- **Counterattacks:** defend or withdraw; fight it yourself in 3D if you get
  there in time.
- **Occupied settlements** (in our system only; the workshop and settlers stay
  yours): they show as `<Name> - OCCUPIED` on the Pip-Boy map. Liberate them by
  an ordered assault or in person; during the fight the settlers are locked up
  and may break out. Settlers also **rise up** on their own; a crushed uprising
  is punished.
- **Lairs taken by an assault** are found swept of their fighters when you walk
  in; named characters are left alone.
- **The C.H.A.S.E. holotape:** order assaults, raids and liberations (the target
  shows on the Pip-Boy map, with a win estimate before you send anyone), steer
  battles under way, read reports.

### Under the hood
- **Save-safe.** The simulation lives in C++ and the F4SE co-save; spawned actors
  are deleted; no Papyrus arrays piling up. Anniversary Edition (1.11.x) via
  Address Library; Old-Gen and Next-Gen builds planned.

## Repository layout

| Path | What |
|---|---|
| `core/` | Pure C++20 simulation (no game headers) + unit tests + `dplc_cli` |
| `plugin/` | F4SE DLL (CommonLibF4): co-save, Papyrus natives |
| `papyrus/` | `.psc` scripts |
| `esp/` | Backup of `DPLC.esp` (made in the Creation Kit) and its compiled fragments |
| `data/DPLC/` | `roads.json`, `zones.json`, `balance.json` (**road positions are placeholders**) |
| `docs/` | Design documents, Creation Kit guide, testing, C.H.A.S.E. text |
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
Creation Kit setup: see [`docs/CK_SETUP.md`](docs/CK_SETUP.md).
Design: see [`docs/DESIGN.md`](docs/DESIGN.md) and [`docs/PHASE2_DESIGN.md`](docs/PHASE2_DESIGN.md).
Testing: see [`docs/TESTING.md`](docs/TESTING.md).

## Compatibility goals

Unofficial Fallout 4 Patch, We Are The Minutemen, You and What Army 2, Addictol and
Sim Settlements 2 — by never editing vanilla records and detecting other mods at
runtime. See the design doc.

## Roadmap

Done or being tested: supply lines, the war layer, escorts, quest factions,
battles in rounds, occupied settlements and uprisings, the holotape.

Next, in this order (details in [`docs/PHASE2_DESIGN.md`](docs/PHASE2_DESIGN.md)):
1. Checkpoints the Minutemen build by themselves
2. Smarter enemies in 3D (combat styles, squads, Gunner tactics)
3. Enemies that answer your plans
4. Unrest and revolution; the army supports uprisings
5. Creeping barrage
6. Vertibirds (after the Brotherhood falls)

Also planned: more sectors and factions (feral ghouls, mirelurks, deathclaws,
the Forged), real road positions captured in game, a map-based order screen.

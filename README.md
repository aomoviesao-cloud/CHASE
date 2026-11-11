# Dynamic Faction Patrol & Logistics Commander (DPLC)

A Fallout 4 modification that adds a persistent simulation of supply logistics and
territorial conflict to the Commonwealth. The simulation runs independently of the
player's position; the game layer renders only the parts near the player (convoys,
checkpoints, battles) and removes them again when they are no longer needed.

In game the system is presented as C.H.A.S.E., a pre-war Army field manual on a
holotape. Its text is written by a hired writer, not generated.

**Status:** in development. Targets Fallout 4 Anniversary Edition 1.11.x with F4SE
0.7.x (Address Library). Parts of it have been verified in game; the current state of
each feature is kept in [`docs/PHASE2_DESIGN.md`](docs/PHASE2_DESIGN.md) ("Status").

## Design

The mod has three layers:

1. **Simulation (`core/`)**: a self-contained C++20 library with no game headers.
   It owns all state, advances in fixed steps (at most 0.25 game hours) with a
   seeded random generator, and is covered by unit tests.
2. **Game bridge (`plugin/`)**: an F4SE DLL built on CommonLibF4. It stores the
   simulation in the F4SE co-save, exposes it to Papyrus as native functions and
   performs the few operations Papyrus cannot (scanning loaded cells to place
   checkpoints, renaming map markers, finding actors inside a location).
3. **Scripts (`papyrus/`)**: a quest script that synchronises the game clock with
   the simulation, reacts to its events and spawns or removes actors and objects
   near the player.

Static data lives in JSON (`data/DPLC/`): the road graph, faction sectors, balance
values and name lists. No vanilla record is edited; other mods are detected at run
time.

## Models

**Road network.** Nodes are the game's own map markers, read from `Fallout4.esm`
(`tools/esm/`), plus a few bridges measured in game. Routes are found with A* on a
cost of length weighted by threat, so planners take a detour when a road is
dangerous enough.

**Threat.** Each faction sector is an influence zone (centre, radius, strength,
activity). The threat on a road segment is derived from the zones it crosses and is
reduced by checkpoints. Ambushes follow a hazard rate per hour that depends on the
threat level, time of day (for creatures) and the faction's memory of that road.

**Convoys.** Cargo consists of real item forms with their weights; carrier capacity
limits a convoy. A convoy under attack holds for a time derived from the player's
travel time to it and the escort's chance of winning. A convoy that is overrun
transfers its cargo to the attacking lair, where it later equips the enemy.

**Territory.** Sectors change hands when their lair is cleared or an assault
succeeds. Held sectors are counterattacked at a rate that depends on the frontline
and on faction doctrine (e.g. organised retreat for Gunners, scattering for
raiders). A 32 x 32 province grid follows the frontline for map display.

**Battles.** Off-screen battles are resolved in hourly rounds. Each side inflicts
losses proportional to its effective power (troops x plan modifiers x supply x
morale); morale falls with losses and a side below the rout threshold breaks.
Enemies learn plans that are used often against them, and a familiar trick
backfires. Organised factions may send relief from neighbouring sectors when an
attack lasts, and may feint at one target before striking another. When the
player is present, the battle is fought in 3D and the result is written back.

**Army.** Manpower is recruited from owned settlements up to a cap per settlement;
enemy strength scales with the size of the player's army. Weapons and supplies are
held in an arsenal, consumed in battle and replenished by convoys and salvage.
Named soldiers gain rank with experience; spies, a front commander, automatic
garrisons and a quartermaster let the player delegate.

## Repository layout

| Path | Contents |
|---|---|
| `core/` | Simulation library, unit tests (`dplc_core_tests`), data validator and test driver (`dplc_cli`) |
| `plugin/` | F4SE DLL (CommonLibF4 as a git submodule, built with xmake) |
| `papyrus/` | Papyrus sources; the native interface is `DPLC:Plugin` |
| `esp/` | Backup of `DPLC.esp` (made in the Creation Kit) and its compiled fragments |
| `data/DPLC/` | `roads.json`, `zones.json`, `balance.json`, `names.json` and placement data |
| `docs/` | Design documents, Creation Kit setup, test levels, holotape text |
| `tools/` | Scripts that read `Fallout4.esm` to extract map markers and placement data |

## Building

Core library and tests (any OS with CMake and a C++20 compiler):

```bash
cmake -S core -B core/build
cmake --build core/build --config Release
./core/build/Release/dplc_core_tests
./core/build/Release/dplc_cli data/DPLC
```

`dplc_cli` validates the data files and prints the terminal reports, so changes to
roads or balance values can be checked without starting the game.

The DLL and Papyrus scripts: see [`plugin/README.md`](plugin/README.md). Creation Kit
steps: [`docs/CK_SETUP.md`](docs/CK_SETUP.md). Test procedure:
[`docs/TESTING.md`](docs/TESTING.md).

## Compatibility

Designed to load alongside the Unofficial Fallout 4 Patch, We Are The Minutemen, You
and What Army 2, Addictol and Sim Settlements 2. Sectors that another mod takes over
(for example Gunners Plaza with Sim Settlements 2 Chapter 2) are switched off when
that mod's file is present. All simulation state is kept in the co-save, and every
actor the mod spawns is deleted when it is no longer needed, so the mod does not grow
the save file.

## Documentation

- [`docs/DESIGN.md`](docs/DESIGN.md): architecture and phases
- [`docs/PHASE2_DESIGN.md`](docs/PHASE2_DESIGN.md): the war layer, decisions and status
- [`docs/SOS_HOLD_TIME.md`](docs/SOS_HOLD_TIME.md): how long a convoy holds under attack
- [`docs/CHASE_TERMINAL.md`](docs/CHASE_TERMINAL.md): holotape text

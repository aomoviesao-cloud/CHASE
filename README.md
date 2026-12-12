# C.H.A.S.E.: logistics and war for the Commonwealth

A Fallout 4 modification that adds a persistent simulation of supply logistics and
territorial war to the Commonwealth. The simulation runs whether or not the player is
near; the game layer shows only the parts close to the player (convoys, checkpoints,
camps, battles) and removes them again when they are no longer needed.

In game the system is presented as C.H.A.S.E. (Convoy Handling And Supply Execution), a
pre-war Army logistics program on a holotape, with a command window and a war map. Its
text is written by a hired writer, not generated. Internally the project is still
called DPLC (Dynamic Faction Patrol & Logistics Commander): file names, the plugin
`DPLC.esp`, the DLL `DPLC.dll` and the Papyrus namespace `DPLC:` use that name.

**Status:** in development. Targets Fallout 4 Anniversary Edition 1.11.x with F4SE
0.7.x (Address Library). Parts of it have been verified in game; the save format is at
version 25.

## Design

The mod has four layers:

1. **Simulation (`core/`)**: a self-contained C++20 library with no game headers. It
   owns all state, advances in fixed steps (at most 0.25 game hours) with a seeded
   random generator, and is covered by unit tests.
2. **Game bridge (`plugin/`)**: an F4SE DLL built on CommonLibF4. It stores the
   simulation in the F4SE co-save, exposes it to Papyrus as native functions and does
   what Papyrus cannot or should not (scanning loaded actors and cells, planning
   checkpoint layouts, building the war map data).
3. **Scripts (`papyrus/`)**: the `DPLC:Controller` quest script and its helper scripts
   (world data, events, 3D battles, checkpoints, settlement war, command window,
   holotape). They keep the game clock and the simulation in step, react to its events
   and spawn or remove actors and objects near the player.
4. **Window (`ui/`)**: the command window and war map, built on the game's own
   `Workshop_CaravanMenu.swf` with an ActionScript class of the mod's own.

Static data lives in JSON (`data/DPLC/`). No vanilla record is edited; other mods are
detected at run time.

## Models

**Road network.** Nodes are the game's own map markers, read from `Fallout4.esm`
(`tools/esm/`), plus a few bridges measured in game; roads follow the paths traced from
the game's world map (`tools/map/`). Routes are found with A* on length weighted by
threat, so planners take a detour when a road is dangerous enough.

**Threat.** Each faction sector is an influence zone (centre, radius, strength,
activity). The threat on a road segment comes from the zones it crosses and is reduced
by checkpoints. Ambushes follow a hazard rate per hour that depends on the threat, the
time of day (for creatures) and the faction's memory of that road.

**Convoys.** Cargo consists of real items with their weights, held whole while on the
road (modded and legendary items keep their data); carrier capacity limits a convoy. A
convoy under attack holds for a time derived from the player's travel time to it and
the escort's chance of winning. A convoy that is overrun leaves its cargo with the
attacking lair, where it equips the enemy.

**Places and ground.** 312 places (`sites.json`) carry their own people, read from the
actors `Fallout4.esm` places in and around them (`tools/esm/site_factions.py`): who they
are (weighed by fighting strength), how many stand inside and outside, and where they
stand. On the war map's province grid a place holds its grounds, the ground where its
people stand, and the land round it as far as its numbers carry; armies hold their
whole sector, creatures only where they stand. A cleared place is nobody's until
someone moves in. Armies and settlements also project a claim (influence), shown pale:
a claim takes no ground. Places the player has not found or scouted are shown as
unknown, and places in disguise show what they pretend until a quest reveals them.

**Territory.** Sectors change hands when their lair is cleared or an assault succeeds.
Held sectors are counterattacked at a rate that depends on the front and on faction
doctrine (organised retreat for Gunners, scattering for raiders). Armies (Gunners, the
Brotherhood, the Institute) can cut off and encircle a sector; raiders and super mutants
cannot. The Brotherhood, the Railroad and the Institute take sides from the main quest's
progress; a faction that falls leaves a fading remnant in the field.

**Battles.** Off-screen battles are resolved in hourly rounds. Each side inflicts
losses proportional to its effective power (troops x unit strength x plan modifiers x
supply x morale); morale falls with losses and a side below the rout threshold breaks
or gives up. Enemies learn plans used often against them, and a familiar trick
backfires. Organised factions may send relief from neighbouring sectors and may feint
at one target before striking another. When the player is present, the battle is
fought in 3D and the result is written back.

**Army.** Manpower is recruited from owned settlements up to a cap per settlement;
enemy strength scales with the size of the player's army. Weapons and supplies are held
in an arsenal, consumed in battle and replenished by convoys and salvage. Artillery
fires from settlements with guns once the Castle's guns are restored. Named soldiers
gain rank with experience; spies, a front commander, automatic garrisons and a
quartermaster let the player delegate. Camps from You and What Army 2 count as the
Minutemen's own.

**Checkpoints.** Posts are built on roads by construction convoys (chosen, or
automatic on dangerous crossroads), manned, and mothballed when quiet; enemy armies
build posts of their own. Near the player a post is laid out in 3D on clear ground
beside the road.

## Repository layout

| Path | Contents |
|---|---|
| `core/` | Simulation library, unit tests (`dplc_core_tests`), data validator and test driver (`dplc_cli`) |
| `plugin/` | F4SE DLL (CommonLibF4 as a git submodule, built with xmake) |
| `papyrus/` | Papyrus sources; the native interface is `DPLC:Plugin` |
| `ui/` | ActionScript of the command window and war map |
| `esp/` | Backup of `DPLC.esp` (made in the Creation Kit) and its compiled fragments |
| `data/DPLC/` | Roads and their paths, sectors, places, stray creatures, camps, balance values, names, placement data |
| `docs/` | Design documents, test levels, holotape text, writing sheets |
| `tools/` | Scripts that read `Fallout4.esm` and the world map texture to produce the data |

## Building

Core library and tests (any OS with CMake and a C++20 compiler):

```bash
cmake -S core -B core/build
cmake --build core/build --config Release
./core/build/Release/dplc_core_tests
./core/build/Release/dplc_cli data/DPLC
```

`dplc_cli` validates the data files and prints the terminal reports;
`dplc_cli data/DPLC --provinces` prints the war map's province grid, so changes to the
data can be checked without starting the game.

The DLL, Papyrus scripts, window and package (Windows, xmake):

```bash
git submodule update --init --recursive
cd plugin
xmake build
xmake dplc-papyrus --game="<Fallout 4 folder>"
xmake dplc-ui --game="<Fallout 4 folder>" --ffdec="<JPEXS FFDec folder>"
xmake dplc-package
```

See [`plugin/README.md`](plugin/README.md) for details and
[`docs/TESTING.md`](docs/TESTING.md) for the test procedure.

## Compatibility

Designed to load alongside the Unofficial Fallout 4 Patch, We Are The Minutemen, You
and What Army 2, Addictol and Sim Settlements 2. Sectors that another mod takes over
(for example Gunners Plaza with Sim Settlements 2 Chapter 2) are switched off when that
mod's file is present. All simulation state is kept in the co-save, and every actor the
mod spawns is deleted when it is no longer needed, so the mod does not grow the save
file.

## Credits

- Justin Smith: writing, field radio messages (`docs/writers/WRITER_B_FIELD.md`).

## Documentation

- [`docs/DESIGN.md`](docs/DESIGN.md): architecture and phases
- [`docs/TESTING.md`](docs/TESTING.md): test levels
- [`docs/SOS_HOLD_TIME.md`](docs/SOS_HOLD_TIME.md): how long a convoy holds under attack
- [`docs/CHASE_TERMINAL.md`](docs/CHASE_TERMINAL.md): holotape text
- [`docs/PLAYER_README.txt`](docs/PLAYER_README.txt): notes for players

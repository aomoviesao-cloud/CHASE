# Testing DPLC

Test in this order. Each level only needs the one before it to pass.

## Level 0 — Core logic (no game, no Windows)

Already runs automatically: open the repo on GitHub → **Actions** → workflow
**core**. A green check means all unit tests passed and the data files are valid.

Locally (any OS with CMake and a C++20 compiler):

```bash
cmake -S core -B core/build
cmake --build core/build
./core/build/dplc_core_tests
./core/build/dplc_cli data/DPLC sanctuary castle 24
```

Use `dplc_cli` every time you edit `roads.json`, `zones.json` or `balance.json`.

## Level 1 — The DLL loads (no ESP, no Creation Kit)

1. Build `DPLC.dll` (see `plugin/README.md`).
2. Install (a new MO2/Vortex mod is easiest; `xmake dplc-package` in `plugin/`
   builds `out/dist/DPLC-<version>.zip` with exactly these files):
   ```
   Data/F4SE/Plugins/DPLC.dll
   Data/DPLC/roads.json
   Data/DPLC/zones.json
   Data/DPLC/balance.json
   ```
3. Start the game **through F4SE** and load any save.
4. Open `Documents/My Games/Fallout4/F4SE/DPLC.log`. Expected:
   ```
   DPLC loading
   Papyrus natives registered
   roads.json loaded cleanly
   ...
   DPLC network: 16 nodes, 18 roads, 4 zones
   ```

If the game crashes on start, or the log is missing, send the log plus your game
version and the crash log (Buffout 4 / Crash Logger).

## Level 2 — Console smoke test (scripts compiled, still no ESP)

1. Compile the `.psc` files in `papyrus/Source/User/DPLC/` (Creation Kit
   compiler + F4SE script sources): in `plugin/`, run
   `xmake dplc-papyrus --game="<Fallout 4 folder>"`, then `xmake dplc-package`.
   The archive now also holds `Scripts/DPLC/*.pex`; reinstall it in Vortex/MO2.
2. In game, open the console (`~`) and run:

| Command | Expected |
|---|---|
| `cgf "DPLC:Debug.Status"` | "No convoys on the road." and an empty summary |
| `cgf "DPLC:Terminal.ShowThreat"` | Threat Index list, Quincy roads at [5] |
| `cgf "DPLC:Terminal.ShowChokepoints"` | Sanctuary Bridge, Corvega Overpass ... |
| `cgf "DPLC:Debug.SendTestConvoy" "sanctuary" "castle"` | "Test convoy #1 sent" + route status |
| Wait 3 hours (`T`), then `cgf "DPLC:Debug.Tick"` | Notifications: departed / maybe an SOS |
| `cgf "DPLC:Debug.Status"` | Convoy progress % has gone up |
| Wait 12 more hours, `cgf "DPLC:Debug.Tick"` | Delivered or RAIDED |
| `cgf "DPLC:Plugin.AddCheckpoint" "corvega_bridge" 1.0` (shows nothing), then ShowThreat | Lexington - Corvega Overpass drops from [4] to [3]. Roads that leave the checkpoint's range (`checkpointRange`, 8192 units) or run through the Corvega lair keep [4] with the placeholder positions |

**Save/load test:** send a convoy, wait 2 hours, `Tick`, `Status` and note the
progress %, then make a **manual save** (Esc > Save; autosaves are taken when a
wait *starts*, so they hold the old progress), quit to desktop, start the game
again, load that save, `cgf "DPLC:Debug.Status"`. The convoy must still be there
at the same progress.

**Force an ambush:** in `balance.json` set every `ambushPerHour` value to `50`,
then `cgf "DPLC:Terminal.ReloadData"`. Any convoy on a dangerous road gets
ambushed within minutes of game time. Put the values back afterwards.

## Level 3 — Full Phase 1 (after Creation Kit setup)

Follow `papyrus/README.md` to build `DPLC.esp`, then:

- [ ] A convoy crate ships its contents; the items arrive in the destination workbench
- [ ] An ambush shows the SOS message, the quest marker, and the flare when nearby
- [ ] Reaching the marker spawns the convoy and attackers; killing the attackers
      sends the convoy on its way; losing the brahmin gives a RAIDED message
- [ ] Walking into a lair that holds stolen cargo: residents use the stolen
      weapons, the rest is in the boss container
- [ ] Sleeping 24h gives sensible results (no flood of events, no freeze)
- [ ] Save, quit, reload mid-ambush: the SOS state survives
- [ ] Uninstall test: remove the mod from a save, load it, no crash

## What to send back when something breaks

- `Documents/My Games/Fallout4/F4SE/DPLC.log`
- The Papyrus log (`bEnableLogging=1` and `bEnableTrace=1` under `[Papyrus]` in
  `Fallout4Custom.ini`) → `Documents/My Games/Fallout4/Logs/Script/Papyrus.0.log`
- The crash log if the game crashed
- Game version (the current build supports Anniversary Edition 1.11.x only) and
  which step failed

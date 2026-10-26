# Papyrus scripts and Creation Kit setup

> **Status:** all five scripts compile with the CK's PapyrusCompiler 2.8 against
> F4SE's script sources (`ConvoyCrate` uses `GetInventoryItems()`) and the
> vanilla Base sources. From `plugin/`:
>
> ```
> xmake dplc-papyrus --game="D:\SteamLibrary\steamapps\common\Fallout 4"
> ```
>
> Output goes to `out/papyrus/Scripts/DPLC/*.pex`; `xmake dplc-package` adds it to
> the mod archive. The natives script is `DPLC:Plugin`, not `DPLC:Native`:
> `Native` is a Papyrus keyword and cannot be a script name.

| Script | Attach to | Purpose |
|---|---|---|
| `DPLC:Plugin` | nothing (global natives) | Bridge to `DPLC.dll` |
| `DPLC:Controller` | quest `DPLC_Controller` | Ticks the sim, SOS, 3D ambush, raided gear |
| `DPLC:ConvoyCrate` | a container in each settlement | Ships its contents as a convoy |
| `DPLC:Terminal` | terminal fragments | C.H.A.S.E. reports, checkpoints |
| `DPLC:Debug` | nothing (console `cgf`) | Test helpers, see `docs/TESTING.md` |

## Creation Kit checklist (Phase 1)

Click-by-click walkthrough (Thai): `docs/CK_SETUP.md`.

No holding cell is needed: at the first SOS `DPLC:Controller` places its own
marker from the vanilla `XMarkerHeading` next to `SanctuaryWorkshopREF`
(0x000250FE, persistent, Commonwealth), then moves it there before every
`SetPosition`, because `SetPosition` never changes cells.

1. **New plugin** `DPLC.esp` (ESL-flag it if you stay under 4096 records).
   Masters: `Fallout4.esm` only. No vanilla records are edited.
2. (No holding cell; see above.)
3. **Quest `DPLC_Controller`**
   - Start Game Enabled, Run Once off, priority 50.
   - Alias `SOSTarget` (Optional, Allow Disabled) — left empty, filled by script.
   - Objective 10: "Answer the convoy's distress call" → target alias `SOSTarget`.
   - Attach `DPLC:Controller`, fill properties:
     - `XMarkerHeading` = `XMarkerHeading` (Auto-Fill), `SOSAlias` = `SOSTarget`
     - `LvlRaider` = `LvlRaider`, `LvlGunner` = `LvlGunner` (Auto-Fill)
     - `LvlSuperMutant` = `LvlSupermutantMixed`, `LvlBrahmin` = `EncBrahminPack`
       (Fallout4.esm has no `LvlSuperMutant` / `LvlBrahmin`)
     - `LvlConvoyGuard` = `LvlMinuteman`
     - `ActorTypeHuman`, `ActorTypeSuperMutant` = the vanilla keywords (Auto-Fill)
     - `RedFlareExplosion` = optional (`FlareGunExplosionNEW`)
     - `GreenFlareExplosion` = optional (a duplicate of it with green light
       and particles; fired when a convoy repels an ambush)
4. **Convoy crate**: duplicate a footlocker, attach `DPLC:ConvoyCrate`, set
   `OriginNode` / `DestinationNode` to ids from `Data/DPLC/roads.json`. Make it
   buildable in workshop mode with a constructible object recipe.
5. **Terminal / holotape**: create the C.H.A.S.E. terminal from
   `docs/CHASE_TERMINAL.md`; each menu item's fragment calls a `DPLC:Terminal`
   global function.
6. **roads.json `form` fields**: for each settlement node, the workshop
   reference (`WorkshopScript` ref) so deliveries land in the workbench; for each
   lair node, the boss container reference.

## Capturing road coordinates

At each junction / bridge in game, open the console and run:

```
player.getpos x
player.getpos y
player.getpos z
```

Copy the three numbers into that node's `"pos": [x, y, z]`. Then validate:

```
dplc_cli path/to/Data/DPLC
```

## Compatibility rules

- Never edit vanilla records in `DPLC.esp`. Detect other mods at runtime with
  `Game.IsPluginInstalled("WeAreTheMinutemen.esp")` etc.
- Spawned actors are always `Delete()`d after the fight, so saves don't grow.

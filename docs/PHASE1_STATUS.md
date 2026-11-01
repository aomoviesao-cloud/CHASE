# Phase 1 status (2026-10-30)

Legend: DONE = built and seen working · PARTIAL = built, open problem or not yet
verified in game · TODO = not built yet. Scope from `docs/DESIGN.md`.

## 1. Foundation
| Item | Status |
|---|---|
| core sim: roads/A*, threat, attrition, ambush, raids, loot ledger, checkpoints, save, config, reports | DONE (27 unit tests; save format v2, v1 saves still load) |
| DLL builds and loads on AE 1.11.240 | DONE (Level 1) |
| co-save save/load | DONE (seen in game) |
| Papyrus: 5 scripts compile | DONE |
| Controller quest pumps the sim by itself | DONE |
| Package + Vortex install | DONE (but `DPLC.esp` is still a loose file in Data, not in the zip) |

## 2. Convoy crate
| Item | Status |
|---|---|
| Buildable crate, 4-button menu, dispatch | DONE |
| Crate finds its own settlement | DONE |
| Dynamic destination choice | DONE 2026-10-30: main menu shows `Destination: <name>`, "Change destination" cycles (buttons cannot show alias names; see "Solved: crate menu") |
| Cargo reaches the destination workbench | DONE 2026-10-30 (.308 rounds seen in the workbench) |
| Brahmin / robot choice | Owner's decision: Brahmin only |
| Escort power from real gear | Phase 2 round 2 (docs/PHASE2_DESIGN.md), waits for CK part F |

## 3. SOS and ambush
| Item | Status |
|---|---|
| Objective + map marker | DONE |
| Dynamic hold (distance x escort) | DONE |
| No flashing objective while sleeping/waiting | DONE |
| Red flare | TODO (set `RedFlareExplosion` = `FlareGunExplosionNEW`) |
| Green flare, radio SOS sound | TODO (VFX/sound: human work) |
| 3D fight on arrival | TODO in game (code written; needs real coordinates) |

## 4. Raided gear
| Item | Status |
|---|---|
| Loot ledger + expiry | DONE (console test) |
| Lair residents equip stolen gear, rest in boss chest | TODO in game (code written; lair `form` = boss containers not set) |
| Clearing a lair lowers zone threat | Replaced by the Phase 2 war layer (docs/PHASE2_DESIGN.md): the sector is held until retaken |

## 5. Checkpoints
| Item | Status |
|---|---|
| Threat cover | DONE (console test) |
| "Establish checkpoint here" from the terminal | PARTIAL (code; waits for the terminal) |
| Cost (materials + 2 settlers) | TODO |
| 3D static set (sandbags, flag, turret) | TODO |

## 6. Map data (CK_SETUP part D)
| Item | Status |
|---|---|
| 5 settlements: real position, workshop `form`, `location` | DONE |
| All 29 Commonwealth settlements (2026-10-31, from `DPLC:Debug.DumpWorkshops` in game) | DONE; their roads are placeholders (each joins its two nearest nodes). DLC / other worldspaces left out. The crate lists only owned, unoccupied settlements |
| Junctions, bridges, lairs: real positions | 2026-11-01: rebuilt from the game's map markers (`tools/esm/map_markers.py` reads Fallout4.esm + the strings file): 35 junctions/bridges/lairs, 80 roads following the Pip-Boy map. The 4 bridges without a marker were logged in game by the owner with `cgf "DPLC:Debug.Mark" "<id>"` (Sanctuary, Corvega Overpass, Charles River, Charlestown); the guessed Mystic bridge does not exist, so Tucker Memorial Bridge (mined, roads "rubble") is the crossing. Seen in game 2026-11-01: holotape Reports > Threat lists the new roads; a test convoy Sanctuary -> Starlight Drive-In (via Concord, Drumlin Diner) was 76% along after about 3 h, lost 7 rounds to attrition and was delivered. Not yet seen: an SOS on the new roads. The SOS spot is put on the navmesh when the player arrives (heights come from nodes). Not yet checked in game |

## 7. Terminal and holotape (CK_SETUP part C)
| Item | Status |
|---|---|
| C.H.A.S.E. text (writer) | DONE |
| Terminal script | DONE |
| Holotape in the CK, given on install | TODO (owner will describe terminal changes first) |

## 8. Compatibility and release
| Item | Status |
|---|---|
| No vanilla record edits | DONE (esp checked each time) |
| Runtime detection: UFO4P, WATM, YAWA2, Addictol, SS2 | PARTIAL: detected and logged in DPLC.log (plugins via Game.IsPluginInstalled, Addictol.dll in the DLL); no behaviour change yet (Phase 2 design) |
| Uninstall mid-game test | TODO |
| Esp in the zip, ESL flag | TODO |
| Restart DPLC_Controller when the mod updates | DONE (`QUEST_VERSION`; the owner's save restarted and the aliases work) |
| Old-Gen / Next-Gen builds | Later (owner's decision) |

## Human work still needed
Quest name, button labels, menu texts (placeholders now), green flare, radio
sound, holotape logs, icons.

## Solved: crate menu (2026-10-30)
Verified in game: the menu opens with `Destination: Red Rocket Truck Stop`,
"Change destination" steps to Starlight Drive-In, and a dispatched convoy's
.308 rounds arrived in the destination workbench. History below.
In game the crate's main menu shows `Destination: [...]` and the destination
menu shows one blank button + Back. `[...]` means `<Alias=...>` text
replacement works but the alias is empty. Most likely cause: DPLC_Controller
was already running in the owner's save before the location aliases
(DestSlot1..9, DestChosen) were added in the CK, and a running quest does not
pick up new aliases. Check with `sqv DPLC_Controller`; quick test:
`stopquest DPLC_Controller` then `startquest DPLC_Controller`. Proper fix: the
Controller restarts the quest (or re-inits) when a stored mod version changes.
If names appear but there are still fewer than 4 buttons, look at how
`DPLC_DestinationSlots` is set (player SetValue) vs the `GetValue > n`
conditions.

Checked 2026-10-30: the esp is as the scripts expect (location aliases IDs
1..10, buttons `GetValue DPLC_DestinationSlots > n` on Subject, AVIF type
Variable) and all five settlement LCTN IDs in roads.json are real Location
records in Fallout4.esm. Fix in code: `DPLC:Controller.QUEST_VERSION` (now 2);
on load, a save whose running quest has an older version stops and starts
DPLC_Controller once (sim state is in the DLL/co-save; an active SOS is put back
on the map). Bump `QUEST_VERSION` whenever the esp changes the quest's aliases,
objectives or stages. `FillDestinationSlots` now warns on screen if a name
cannot be set. Diagnostic: `cgf "DPLC:Debug.CrateMenu" "sanctuary"` shows the
slot count, the player's AV and each alias.

In game 2026-10-30: CrateMenu showed `running True, slots 4, AV 4` and all four
names in aliases 1-4 (alias 10 = chosen), yet the destination menu still showed
one blank button + Back: Fallout 4 does not replace `<Alias=...>` on message
buttons (they render empty; only the highlighted one is visible). Changed:
"Change destination" now steps to the next settlement and reopens the main menu,
whose text shows `<Alias=DestChosen>`. `DPLC_ConvoyDestinationMenu` and the
DestSlot aliases stay in the esp, unused.

Next test 2026-10-30: the main menu text also shows `Destination: [...]`
although DestChosen is filled (CrateMenu showed alias 10 = Red Rocket), so
`<Alias=...>` does not resolve in these messages at all (cause unknown; Papyrus
logging is off on the owner's machine). Now the crate names the current
destination in a HUD notification when it opens and on each "Change
destination". The `Destination:` line in `DPLC_ConvoyCrateMenu` can be removed
in the CK later. Owner rejected that: the notification only appears after the
box closes.

Real cause (2026-10-30): Fallout 4 messages read alias names from the quest's
stored instance text (`TESQuest::instanceData`, `BGSQuestInstanceText::stringData`
= alias ID -> form ID), which the engine only writes for aliases flagged
"Stores Text" (`kStoreName`). Our aliases were not flagged, so ForceLocationTo
changed nothing on screen. New native `DPLC:Plugin.SetAliasText(quest, aliasID,
form)` flags the alias and writes the entry (creating the instance entry if
there is none); the Controller calls it on every slot fill. The list menu is
back (no notifications). In game: the main menu now shows
`Destination: Red Rocket Truck Stop` (fixed), but the list menu still has 4
blank buttons (the gap above the highlighted one is three buttons tall): the
engine does not run text replacement on message buttons, and the raw
`<Alias=...>` is dropped like an unknown HTML tag. So "Change destination"
steps to the next settlement and reopens the main menu, which names it.
`DPLC_ConvoyDestinationMenu`, `DPLC_DestinationSlots` and DestSlot1..9 are
unused (can be deleted in the CK later). Cycling verified in game.

## Suggested order
1. ~~Finish the crate~~ (done 2026-10-30).
2. Part D: real road coordinates (unblocks the 3D fight and raided gear).
3. Test the 3D fight and raided gear.
4. Part C: terminal + holotape (after the owner's input).
5. Checkpoint 3D set, mod detection, uninstall test, release packaging.

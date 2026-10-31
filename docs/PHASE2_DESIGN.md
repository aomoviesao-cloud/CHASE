# Phase 2 design: territory and frontline war

Agreed with the owner 2026-10-30 (Thai discussion; summary here). Rule kept from
Phase 1: the simulation decides, the 3D game only *shows* it near the player
("Bethesda's train hat": no armies walk across the map; spawned actors are
deleted after each fight). No vanilla record edits; WATM/YAWA2/SS2 are only read.

## 1. Territory
- Every zone in `zones.json` is a sector with an **owner**: its hostile faction or
  the player. Clearing a lair (`roads.json` lair `zone`) takes the sector for good,
  until the enemy retakes it. No timer any more.
- **Frontline**: a player sector whose edge is within `frontlineGap` of an
  enemy-held sector. Everything else is rear area.
- Counterattacks: enemy factions attack player sectors, often on the frontline,
  rarely in the rear (`doctrine.<faction>.attackPerDay`, `rearAttackFactor`).
- The game respawning a cleared lair = an immediate counterattack on its sector.

## 2. Faction doctrine (`balance.json` "doctrine")
| | raiders | gunners | supermutants |
|---|---|---|---|
| Losing a sector | scatter (residual threat) | orderly retreat: part of the strength regroups in their nearest sector | scatter, but counterattack hard |
| Decisive defeat | - | **rout**: stragglers on the roads for a few days, weaker counterattacks | - |
- Morale in the 3D fight (round 3): low-rank enemies flee when outnumbered or
  flanked; rarely defect and shoot their commander (actor with the Boss loc ref type).

## 3. Forces (Minutemen and others)
- **Manpower pool**: 0.5 recruits per owned settlement per day x (1 + progress),
  progress = 1/3 each for Taking Independence, Old Guns, Defend the Castle;
  recruiting starts when the player is General, checked like the game does (Taking Independence stage 1000); Old Guns and Defend the Castle add half each. Casualties are lost for good.
- Sectors hold a **garrison** taken from the pool; checkpoints add defense.
- On an attack the player chooses **Defend** (garrison fights; the player may come
  and fight in 3D) or **Withdraw** (sector and its checkpoints lost, garrison saved).
  No answer by the deadline = Defend.
- Faction rules: Minutemen/none and Railroad -> Minutemen or settlers; Institute ->
  synths or settlers; Brotherhood -> settlers only. Settlers: unnamed only, picked
  one by one in a cycling menu, absent from their settlement while on duty.

## 4. Player-led battles (round 3)
- Battle plan before an assault: frontal, flank (second squad from a flank point),
  encircle. Orders during the fight from a hotkey menu: advance, hold, retreat.
- On screen at most ~8-12 friendly soldiers; reinforcement waves drawn from the
  pool until it runs out. Retreat: soldiers run to the rally point and are
  removed; those who make it return to the pool.
- Flank and rally points per base are captured in game (like CK part D).

## 5. Convoy escorts (round 2)
- Brahmin only (robot option dropped). Escort = Minutemen/synths/settlers by the
  rules above; power from player level + Minutemen progress + optional "Escort
  gear" (new crate menu button opening a second container).

## Rank rule and morale (owner's decisions, 2026-10-30)
- The player commands only troops of a faction he leads: Minutemen once General (Taking Independence stage 1000; was: The First
  Step (Preston names him General; also while in the Brotherhood or Railroad), synths after Nuclear
  Family (Inst308, Director). Brotherhood (never Elder) and Railroad: settlers only.
- Minutemen and synths are separate pools (synths: `synthPerDay` for a Director)
  and may march together, at a morale cost: Minutemen mistrust synths.
- Morale 0..100 per escort (`escortMorale`): Minutemen 60 (+ progress), settlers
  40, synths feel nothing (100 alone, never rout, never come back from a lost fight),
  + gear, - mixing. Power x (0.75 + 0.5 x morale/100). Beaten below `routMorale`:
  the escort routs (half as many get home; "escort broke and ran"). Round 3 adds
  morale in the 3D fights (our soldiers can flee too) and for garrisons/assaults.

## Quest factions and remnants (round 4, owner's decisions 2026-10-30)
| Faction | Friendly / led | Hostile | Destroyed |
|---|---|---|---|
| Minutemen | recruiting; artillery near the Castle after Old Guns | - | - |
| Brotherhood | patrols: highway ambushes x0.6 (member) | its zones threaten | remnant zones fade (~45 days) |
| Railroad | intel: ambushes x0.75 (member) | its zones threaten | gone (no remnant to speak of) |
| Institute | synths for a Director | synth raids anywhere (teleport) | raids stop; remnant zones fade; Director keeps the synths he has |
- Standings come from quests (Shadow of Steel, Road to Freedom; endings: Airship
  Down / Rockets' Red Glare, End of the Line / A Loose End, The Nuclear Option x3)
  and `Faction.IsPlayerEnemy()`; IDs checked against the strings file.
- Zones of quest factions (`faction` brotherhood/railroad/institute in zones.json)
  only threaten while hostile or as a fading remnant. None exist yet: they need
  real positions (CK part D).
- Open question for the owner: the Institute counts as hostile whenever its
  faction is the player's enemy, which may be early in the game.

## Round 5: battles, plans, supply, checkpoints (owner's decisions 2026-10-31)
- **Holotape only** (no terminal furniture): all orders and reports in the
  C.H.A.S.E. holotape (same terminal UI, usable anywhere).
- **Battles take rounds** (1 game hour each) instead of one roll: losses both ways
  from power x plan x morale x supply; morale falls with losses and being
  outnumbered; a side below `routMorale` routs. Orders can change mid-battle,
  reaching the field after `commandDelayHours` (0 = off, an option for players
  who dislike it). Field reports: a HUD notification at key moments and a log in
  the holotape. Fog of war: enemy numbers are estimates unless there is intel
  (friendly Railroad or a checkpoint nearby).
- **Plans**: Frontal, Flank, Encircle (no rout: fight to the end), Ambush,
  Hit-and-run (short), Feigned retreat, Night raid, Barrage (needs the Castle
  artillery), Siege (slow, cheap, starves the enemy). Minutemen fight best with
  ambush / hit-and-run / feigned retreat / night raid; synths with frontal /
  encircle / siege.
- **Enemies read you**: each faction remembers the plans used against it (and the
  roads convoys use); familiar plans work less, familiar tricks (ambush, feigned
  retreat) backfire. Gunners/Brotherhood learn fast, raiders slowly, super mutants
  hardly; memories fade. Busy convoy roads get ambushed more.
- **When attacked**: defend (any plan), withdraw, feigned retreat, reinforce
  (garrison from the pool), spoiling attack (hit their staging area; success
  cancels the attack), artillery (Barrage, in range of the Castle).
- **Operations**: assault an enemy sector (win = take it), raid its supply /
  harass (it weakens for a few days and attacks our nearby sectors less). Ordered
  from the holotape; the player may also go and fight them in 3D (round 3).
- **Supply**: Minutemen feed themselves within 2 cells (8192 units) of an owned
  settlement or a checkpoint (relay), or near a settlement that got a convoy in the
  last few days; beyond that power drops.
- **Checkpoints**: built from the holotape near a road node; cost wood + steel +
  concrete + 2 soldiers from the pool; give early warning (attacks on their sector
  come later), relay supply, can stand in enemy land as outposts, and are raided on
  their own. 3D set from vanilla objects. Enemy checkpoints: not yet.
- **Field commanders**: Preston Garvey (morale) or Ronnie Shaw (artillery) lead
  when the player is absent. They are never killed: a lost battle wounds them for
  a few days. The player present adds the General's morale bonus.
- **Synth raids** start once the player has been to the Institute (MQ207
  Institutionalized, 0x229EC), hostile or destroyed rules as in round 4.

## Open questions for the owner (2026-10-31, asked, not yet answered)
1. Settlements captured by the enemy: proposed "occupied" state in our system only
   (no recruits, no convoys to/from it, no supply; liberate by assault or by
   clearing the occupiers in 3D), NOT changing real workshop ownership (SS2/WATM
   risk). Owner to choose occupied vs real loss, and whether settlers vanish
   while occupied. Frontline settlements get attacked; defense = the game's
   workshop Defense rating + garrison + checkpoints.
2. Lair taken by an ordered assault while the player is away (e.g. Corvega): when
   the player walks in, generic (unnamed, non-quest) enemies are found dead.
   Proposed, awaiting a yes.
3. Player-led 3D assaults into interiors: followers through doors (CK), 4-6 at a
   time, plans limited indoors; needs entry points (CK part D). Round 3.

## Status
- In game 2026-10-31: recruiting works (10 Minutemen after a day; bugs fixed: the
  General check is Taking Independence stage 1000 like the game's own QF_RR01, and
  recruiting refreshes on load and before simulating a time jump); an ordered
  assault on Quincy started (#1). Reports use the game's place names. Console
  messages are developer tools; real UI = holotape pages + writer's text + War Map.
- Round 5 code done 2026-10-31, not yet seen in game: battle.hpp/.cpp (rounds,
  plans, morale, routs, retreat orders), radio delay, plan and road memory,
  defense plans, spoiling attacks, assaults and raids with supply, checkpoints
  with troops / warning / relay / raids, Preston and Ronnie (wounded, never killed),
  fog-of-war field reports, holotape functions (DPLC:Terminal), console helpers
  (DPLC:Debug Assault/Raid/Spoil/Plan/Retreat/Commander/Battles); save v7, 49 tests.
  Holotape menus need CK part C (with the writer's text).
- Round 4 code done 2026-10-30, not yet seen in game: faction standings, remnants,
  perks, synth raids, artillery (save v6, 40 unit tests).
- Round 2b code done 2026-10-30 (rank rule, synth pool, morale; save v5, 36 unit
  tests); CK part F updated: escort menu 5 lines / 8 buttons, crate menu shows
  power and morale. Quest IDs re-checked against the strings file (the old
  milestone IDs were wrong: Min01 is "Sanctuary", Min207 "Inside Job").
- Round 2 code done 2026-10-30, not yet seen in game: `escortPower` (core, tested),
  soldiers travel with the caravan (taken from manpower, back on delivery/cancel,
  some lost on a won ambush, 30% back after a raid; save v4), natives GearPower /
  EscortPower / RecruitBonus, crate escort menu (soldiers +/-, cycle unnamed
  settlers by level and gear, escort kit container whose items travel as cargo),
  settlers disabled while away, returned home on delivery, 70% killed in a raid.
  Faction rule by player faction membership. Waits for CK part F; until then the
  old 4-button crate menu works and no escort goes along. Known limits: a disabled
  settler may still count for workshop production; the 3D ambush still spawns two
  generic guards whatever the escort is (round 3).
- Console test passed in game 2026-10-30: ClearLair quincy (gunners fall back,
  Quincy roads [5] -> [1]), Attack (counterattack in 6 h), 7 h wait with no
  garrison -> "has fallen", sector back to the gunners, manpower rose 1 -> 2.
- Attack menu seen in game 2026-10-30 (after CK part E): 'Counterattack on Quincy Ruins.',
  hold chance and hours shown; Withdraw -> 'We left ... The garrison is safe.'
- Round 1 code done 2026-10-30: core (31 unit tests, save
  v3; v1/v2 saves load, a v2 cleared lair becomes a held sector), natives, Controller
  (OnLocationChange: leaving a cleared lair takes it, entering a held lair that is
  no longer cleared = counterattack; recruitment from owned workshops among the
  roads.json settlements + Min00/01/03/207/301), notifications, console helpers
  in `DPLC:Debug` (ClearLair, Attack, Garrison, War). CK part E done 2026-10-30
  (WarSector alias ID 11, `DPLC_ZoneAttackMenu`); `QUEST_VERSION` is 3. The attack menu
  is not yet seen in game.
- Only two sectors have a lair with a Location (corvega, quincy); the zone map
  and positions are placeholders until CK part D.

## Rounds
1. Core war layer: ownership, frontline, doctrine, counterattacks, defend/withdraw,
   manpower, garrisons; natives; console tests. No CK.
2. Escorts (Minutemen/synth/settler, Escort gear) + CK steps.
3. Player-led assaults, battle plans, orders, morale/rout/defection + CK steps.
4. Terminal/holotape war reports (writer's text) and balancing.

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
*Owner's feedback 2026-11-06:* an order ended at once ("no march, by the time I get
there it is over, and even in time there is nothing to see"). Agreed and built
(save v16, 64 unit tests, not yet seen in game): an order sends an **army on the
march** from the nearest owned settlement with a road to the target
(`startMarch`; the target's node: settlement, post, a sector's lair or the
crossroads nearest its centre). It walks like a convoy and can be ambushed (the
SOS fight spawns up to six of its Minutemen, no Brahmin; lost when none is left).
On arrival the battle starts (event 33 MarchArrived). With the player within 4500
of an assault, raid, attack on a post or feint, the battle is **fought in 3D**
(`takeBattle3D`): up to 9 of our Minutemen come in from his side, up to 10 enemies
(Gunner squads) at the target, morale in 3D on both sides; the result and the
losses, scaled to the real numbers, go back with `resolveBattle3D` (won, lost,
routed); walking away 8000 hands the rest back to the rounds. A 3D battle ends
with a load. With no settlement to march from, the battle starts at once as
before. Liberations keep their own 3D fight (walking into the settlement).
Also fixed from the same play: sectors with no lair node were never swept (now by
their Location or around their centre); "C.H.A.S.E. target" popped up on every
target cycle (now once, cleared on arrival); a crash showing the sector report
(not reproduced outside the game: every report is now logged and capped).
*Second look 2026-11-06:* nothing was seen during the march, "Battles under way"
was empty and the objective read "C.H.A.S.E. target: [...]". Built (installed,
not yet seen in game): an army within 5000 of the player is **seen on the road**
(up to 8 Minutemen walking toward its next crossroads; hidden again past 8000 or
on load); the Battles page lists armies on the march (target, men, hours left)
while no battle runs; 14 creature sectors got their Location, and the three with
none (Glowing Sea, Nahant, Charles River) borrow the nearest place's name.
Agreed, not built: checkpoints anywhere on a road (not only at crossroads).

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

## Settlements and swept lairs (owner's decisions 2026-10-31)
1. **Occupied, settlers stay.** A settlement that falls is occupied in our system
   only: the workshop keeps its owner (no SS2/WATM risk) and its settlers stay. It
   gives no recruits, sends and takes no convoys (crate error -7, convoys on the way
   turn back, it drops off the crate's destination list) and feeds no one (supply).
   Owned settlements within `frontlineGap` of an enemy sector are attacked at
   doctrine attackPerDay x `settlementAttackRate`; same Defend / Withdraw menu as a
   sector. Defense = workshop Defense rating x `defensePerRating` + settlers x
   `settlerMilitia` (fighters) + garrison + checkpoints within homeRange + artillery.
   Liberate by an ordered assault (holotape `LiberateNearest`) or in person:
   walking in brings 3-8 occupiers out around the workbench (spawned, deleted
   after); all dead = free, leaving early counts the dead as a share.
2. **Lair taken by an ordered assault**: when the player walks in, generic enemies
   (not unique, essential, protected or in a quest alias, hostile to the player)
   are found dead; the sweep repeats while he stays inside, the lair is marked
   cleared, and from then on a respawn is a counterattack as usual. No
   counterattack fires before the sweep.
3. **Interior assaults led by the player**: as proposed (followers through doors,
   4-6 at a time, plans limited indoors), later, in round 3, after CK part D.

4. **Pip-Boy shows the loss** (owner's decision 2026-10-31, NOT built yet: test the
   settlement systems in game first). While occupied: the settlement's map marker
   is renamed `<Name> - OCCUPIED` (DLL, ExtraMapMarker name; reapplied on load,
   restored on liberation; icon change not decided, Encampment is the base-game
   option) and a quest objective "Liberate <Name>" with a quest marker (CK: one
   objective + a collection alias, bump QUEST_VERSION; objective text by the
   writer). Workshop ownership stays unchanged, so it still lists under DATA >
   Workshops.

## Occupation, uprisings, reinforcements (owner's decisions 2026-10-31; A built, B-D not)
Seen in game 2026-10-31 at Warwick: settlers and turrets fight the spawned
occupiers (the workshop is still the player's), which the owner finds unrealistic.
Agreed, to build in packages after the CK work, testing each in game:
- **A. Captives and uprisings.** During the liberation fight the settlers are
  hidden (locked up) and turrets are off until liberated. Settlers may break out
  and join the fight: chance when the occupiers are close to losing (half dead),
  higher with settlement Happiness, higher when the player brings Minutemen.
  Off-screen uprisings too: a small daily chance (Happiness, how long occupied),
  win = liberated in the sim.
  *Built 2026-10-31 (not yet seen in game):* when the 3D liberation fight starts,
  every actor linked to the workbench (WorkshopItemKeyword) is handled: settlers
  (WorkshopNPCScript) are disabled, turrets are made unconscious (disabled if the
  game refuses); the player's companion is left alone. All come back when the
  fight ends either way (and on load if a fight was cut short). When half the
  occupiers are dead, one roll: 0.3 + (Happiness - 50)/100, +0.25 with Minutemen
  (MinutemenFaction 0x68043, not yet verified) within 4000 units of the player,
  clamped 0.05-0.9; success re-enables the settlers ("broke out"); turrets stay off.
  Uprisings start at `uprisingPerDay` x Happiness/50, full rate after
  `uprisingRampDays` occupied, never while the player fights there or with no
  settlers. Owner's decision 2026-10-31: an uprising is a battle in rounds
  (BattleKind Uprising, 7), not decided at once. Rebels = settlers x
  `settlerMilitia` x (0.5 + Happiness/100) at settler morale against the
  occupiers; event 20 SettlementUprising at the start (notification, Liberate
  objective shown again: its marker is already on the workbench). If the player
  gets there while it lasts, the occupiers spawn, the settlers are NOT locked up
  (only turrets go off) and the sim battle waits (playerDefending); his kills go
  through DamageOccupiers into the battle (all dead = liberated, leaving early =
  the battle resumes weakened). Won = liberated (19); anything else = event 21
  UprisingCrushed, and a heavy reprisal (owner's decision 2026-10-31): 1-2 generic
  settlers are killed (Controller `Reprisal`; never unique, essential, companions
  or followers). Console: `cgf "DPLC:Debug.Uprising" "<node>"` starts one now.
- **B. The enemy acts.** Occupiers dig in (grow over time to a cap, faster near
  their own sector); an occupied settlement is a base (roads around it more
  dangerous, neighbours attacked); occupiers suppress uprisings by doctrine
  (gunners strict, raiders lax, super mutants careless). **Reinforcements** by
  doctrine: gunners and Brotherhood call them by radio from their nearest sector
  (taken from that sector's strength), raiders none (a few drifters), super
  mutants a few drawn by noise. Counterplay: kill the leader/radio man first,
  our checkpoints between delay them, raiding their sector first means fewer.
  Applies in 3D (a second wave walking in from their direction) and to every sim
  battle.
- **C. The occupation shows in 3D** (needs CK): `<Name> - OCCUPIED` map marker and
  a Liberate quest objective (see 4. above), occupation set dressing from vanilla
  objects (chosen by the owner/team), occupier patrols on nearby roads, radio
  lines near it (writer). Workbench NOT locked (SS2/WATM risk).
- **D. Vertibirds** (needs CK, much testing): Brotherhood reinforcements on foot
  or by vertibird by importance; a vertibird shot down loses its troops.
- **Defend a settlement** (decided 2026-10-31): answering Defend shows a quest
  objective "Defend <Name>" with a marker on its workbench (CK part G3);
  completed when the attack is beaten off, failed when it falls. If the player
  arrives before the deadline the attackers spawn in 3D and that fight decides
  (settlers and turrets help: the settlement is still ours); otherwise the sim
  fights it as now.
- Later (owner's idea 2026-10-31, not now): enemy factions fight each other
  (e.g. super mutants wandering into a raider lair). The lair sweep then should
  kill only the lair's own faction; today it kills any generic hostile in the
  lair's Location while the sweep is open (up to a game day after its last kill).
- Decided 2026-10-31: heavy reprisal after a failed off-screen uprising (1-2
  settlers die). Not decided: looting the workbench into the lair's loot ledger.
- Not decided: lower `settlementAttackRate` while zones are placeholders.

## Roadmap agreed 2026-10-31 (evening talk with the owner and his team)
Order of work: **holotape → automatic checkpoints → combat styles + Gunner plans
→ enemy counters to our plans → unrest/revolution + army support → creeping
barrage → vertibirds.** "Agreed" items get built; "later" items are ideas kept.
A team member asked whether all this is overpowered: every tool has a cost, the
enemy can answer it, effects have caps, and every number lives in balance.json.

### Holotape (next)
- Holotape only for now (no terminal in the world). Placed in the inventory on
  install, as before; a quest gives it later.
- Writer's text (pages, Field Notes) is NOT put in yet: the writer is rewriting
  it. Menus use plain system text; spots for the writer are marked `[TBD]`.
  (Owner allowed re-wrapping Field Notes 11-12 to 40 columns when they go in.)
- Orders: target starts at the nearest one and a "next target" button cycles;
  troops by preset buttons (5 / 10 / 20 / half the pool / all); a confirm page
  shows target, plan, troops and win chance before anything is sent.
- The owner would like to pick targets on a map of the Commonwealth. A custom
  map menu (Scaleform SWF opened by the DLL, art by the team) is the long-term
  goal, after CK part D. For now (owner's choice): each target choice moves a
  quest marker (objective 40) so the Pip-Boy map shows it.
- Seen in game 2026-11-01: holotape in the inventory, every report, target
  cycling with markers on all 4 sectors and their names, the confirm menu, an
  assault sent and listed under Battles. Not yet seen: Liberate, Raid, changing
  a battle's plan, Retreat, Establish checkpoint here; the holotape has no model
  (CK C5 step 5).
- *Code and CK part C done 2026-10-31 (QUEST_VERSION 5):*
  each menu item's fragment calls `DPLC:HoloMenu.Run(page, item)` (vanilla-only, so
  the CK compiles the fragments; a Terminal-type script cannot go in a TERM's
  script box), which reaches `DPLC:Controller.HoloRun` by name; order state and
  markers in `DPLC:Controller` (Holo* functions),
  natives OrderTargets, ForecastOrder (the battle fought out in advance over the
  fog-of-war range, nothing changes), BattleIds, BattlePlace, BattleLine,
  LocationMarker. Minutemen only for now (no synths in orders).

### Plans and guns, told to the player (owner's decisions 2026-11-01, built)
- Plans by kind of order: assault: frontal, flank, encircle, night raid, siege,
  barrage, feigned retreat; raid: hit and run, ambush, night raid; liberation:
  frontal, flank, night raid, siege, barrage. "Next plan" cycles only these.
  Encircle needs `encircleRatio` (1.5) x their numbers, else "cannot send".
  Each plan has one plain line on the order screen; under 25 percent the order
  screen and a box before the confirm say it is likely to fail.
- The guns were too strong (free, unlimited, also in every defense). Now: each
  shot uses a shell (5 steel at The Castle's workbench, counted in game and
  removed when it fires), the guns reload for `artilleryReloadHours` (12),
  without a spotter (a checkpoint near the target, or Railroad intel) a shot does
  half, and `artilleryPower` went from 20 to 10. Defenses and convoy ambushes
  near the Castle also use a shell. Event 22 ArtilleryFired: "Castle guns fired
  near X. Shells left: N." The order screen shows the guns line for a Barrage
  (ready and shells, reloading and hours, no shells, out of range, no spotter)
  and says when it is fought as Frontal; Reports > Sectors shows the guns too.
  Save version 10 (reload time).

### Shells: war industry, batteries, ammo runs (owner's decisions 2026-11-01, NOT built)
Replaces "5 steel at The Castle" (a player could just drop steel there; and a
General should decide, not fetch materials):
- **War industry:** owned, unoccupied settlements add production each day by
  population (like recruiting, and growing with Minutemen progress); nothing is
  taken from the player's workbenches.
- **The Castle is the arsenal:** turns production into shells at about 1 per 4 h,
  stores at most 10.
- **Every owned settlement with vanilla artillery is a battery** (read from the
  vanilla quest MinArtillery's ArtilleryLocations), with its own range, reload
  and shells (makes its own slowly, about 1 per 12 h, stores 3). Reload is shared
  with the vanilla smoke grenade (no firing twice). Occupied settlements' guns do
  not fire for us.
- **Ammo runs:** a battery running low gets shells from The Castle by an
  automatic convoy on the roads, which can be ambushed (shells lost); the player
  is told. Holotape later: priorities between batteries.
- **Donations (optional):** materials given at The Castle (steel 4 + lead 2 + oil 1
  per shell; Fallout4.esm MISC scrap items: steel 0x000731A4, lead 0x000AEC63,
  oil 0x001BF732, read from the esm and oil checked in game 2026-11-01) speed up
  production; never required.
- Guns need Old Guns, which comes after Taking Independence, so there is no
  "before the General" case for guns.
- **Losing The Castle** (a team member's question, owner's decisions 2026-11-01):
  its guns go silent for us, the arsenal stops, the shells stored there are
  taken; batteries keep their own shells and slow production but get no ammo
  runs; settlement production waits (not stored up) until The Castle is
  liberated, which restarts the arsenal from 0 shells. The Castle is the
  Minutemen HQ: while it is lost, Minutemen recruiting is 25% lower.
- **The enemy turns The Castle's guns on us** (owner's idea): only Gunners and the
  Brotherhood can work artillery (raiders and super mutants just loot the
  shells). Their shells: the ones they took, plus 1 per 12 h, at most 3 made.
  They fire on our battles in range (assault, liberation, defense) and our
  convoys passing in range, with the same reload and half power without a
  spotter (a checkpoint of ours near the target cuts their spotters). The order
  screen warns first ("enemy guns at The Castle cover this target"). Retaking
  The Castle gives the guns back.

### The Director's army (owner's decisions 2026-11-01, NOT built; after the shells)
A team member asked whether being the Institute's Director should touch
recruiting. Today it opens the synth pool (`synthPerDay`), used for escorts only.
Agreed (every number in balance.json):
- **Synths in orders:** the holotape order screen gets a troops choice:
  Minutemen / Synths / Mixed. Existing rules hold: synths never rout and never
  come back from a lost fight; mixing costs Minutemen morale. A Director who is
  not the General can then give orders with synths only.
- **Settlers fear the Institute:** while the player is Director, Minutemen
  recruiting is 20% lower; each time synths fight near one of our settlements it
  drops another 10%, fading over 7 days.
- **Teleport:** a synths-only order arrives at once (no road, no ambush on the
  way, no supply line), at most 10 synths per order, then 24 h before the next
  teleport; no reinforcements during that battle. Enemies can learn to meet
  synth attacks (Brotherhood first). Only while the player is Director: if the
  Institute falls, the synths left walk the roads like any army.

### Automatic checkpoints (agreed)
- C.H.A.S.E. builds checkpoints by itself where convoys get hit most (the
  chokepoint report), when the pool has soldiers to spare and a settlement has
  the materials; capped in number; on/off from the holotape.
- *Built 2026-11-01 (save v12, 58 unit tests), not yet seen in game; the holotape
  menu needs CK part H.* Core: `checkpointSites`, `siteDanger`,
  `checkpointSuppliers`, `nextAutoCheckpoint` (starts the day's wait), quiet judged
  on the threat before cover (`rawEdgeIndex`, so a checkpoint's own cover never
  makes its roads look quiet), events 23 CheckpointMothballed / 24
  CheckpointRemanned, `[AUTO]` / `[IDLE]` in the checkpoints report. Papyrus pays with `GetComponentCount`/`RemoveComponents`
  on the supplier's workbench (c_Wood 0x1FAC2, c_Steel 0x1FABD, c_Concrete
  0x5A0C4). Holotape page 4: Next site (marker on the Pip-Boy map), Build
  checkpoint, Automatic on/off. Console before CK part H:
  `cgf "DPLC:HoloMenu.Run" 4 1` (2, 3).
- Seen in game 2026-11-01 (console, before CK part H): Next site lists 16 sites
  with Hyde Park (danger 5) first, its marker on the Pip-Boy map named "Hyde
  Park"; Build took exactly 10 wood, steel and concrete from Jamaica Plain's
  workbench. The owner then asked for a build that takes time and a cost that
  fits the post (below).
- **Construction convoys and tiers** (owner's decisions 2026-11-01, built, save
  v13, 59 unit tests, not yet seen in game): a chosen or automatic checkpoint is
  paid at the supplier's workbench and its materials ride as scrap on a
  construction convoy with the post's soldiers (it can be ambushed: raided
  materials go to the lair; cancelled ones go back). On arrival it builds for
  `checkpointBuildHours` (6): no cover, warning, relay or raids until event 26
  CheckpointBuilt (25 CheckpointBuilding on arrival, `[BUILD]` in the report).
  Tiers by the site's danger (`checkpointTiers`): 0-2 Small post (wood 15, steel
  10, concrete 10; 2 soldiers; strength 1), 3-4 Fortified post (25/20/20 + cloth
  5; 3; 1.5), 5 Bunker (30/35/40 + cloth 10 + circuitry 3; 4; 2). Strength scales
  road cover and defense (strength may now reach 2). "Establish checkpoint here"
  is unchanged (instant, player's own materials).
- Seen in game 2026-11-01: Hyde Park listed as a Bunker; most sites refused
  because no single workbench had the cloth/circuitry. Owner's choice: materials
  are pooled from the 5 nearest owned settlements (nearest first; the convoy
  leaves from the nearest), and chokepoints on quiet roads (index 0) are no
  longer listed. The 4 junctions without their own Location take the nearest
  one's name for the marker (Kendall Hospital, Poseidon Energy Turbine #18-F,
  Gwinnett Brewery, Hub City Auto Wreckers) instead of `[...]`.
- Seen in game 2026-11-01 (console): Drumlin Diner (danger 4) offered as a
  Fortified post paid by Starlight Drive-In and nearby; construction convoy #4
  left, arrived ("is building") and finished ("is ready") after the waits.
  Warwick Homestead (a settlement that is a chokepoint) was offered and refused
  after paying: fixed (settlements and lairs are no sites; BuildRefusal before
  paying). Not yet seen: an ambushed construction convoy, automatic mode,
  mothballing. CK part H done 2026-11-01 (esp checked and backed up). Seen in
  game: the holotape Checkpoints menu, the switch ("Automatic checkpoints: ON"),
  and C.H.A.S.E. at once sending convoy #4 to Drumlin Diner (Hyde Park, a bunker,
  could not be paid for, so it took the next site: fixed the same day, it used to
  lose the day), building, then "ready". Not yet seen: an ambushed construction
  convoy, mothballing and re-manning.
- *3D sets, first version built 2026-11-01, not yet seen in game:* the
  checkpoint nearest to the player (within `checkpointSpawnRange` 6000, outdoors
  in the Commonwealth) gets its tier's "built" or "building" set from balance.json
  (vanilla base objects: SandbagWall01, FlagpoleMinutemen01, the guard post
  furniture, JerseyBarricade01, ShackGuardTower, BarricadeWall01; while building:
  WoodPallet01, DebrisWoodPile01, SandbagPileSmall01 and a Brahmin), turned to the
  road's heading (`siteHeading`: along the most dangerous road at the node), each
  piece and soldier put on the nearest navmesh. Soldiers = the post's troops
  (`checkpointSoldier` LvlMinuteman_Auto); a mothballed post stands empty. All of
  it is deleted beyond `checkpointDespawnRange` (9000), when the post changes
  stage, and on load. Layout numbers are first guesses, to tune in game. Not yet:
  looking for other mods' objects before placing.
  Seen in game 2026-11-01 at Drumlin Diner: building then built sets swapped,
  soldiers stood there, but the set sat beside the diner (junctions are map
  markers, often on a building) and the skirted sandbags looked sunk. Changed:
  Drumlin Diner moved to the road (logged with Debug.Mark), sandbags without a
  skirt, a tighter layout, a per-piece `z`, every piece's position in DPLC.log.
  Junctions taken from map markers may need the same: Mark them where a post goes.
  Seen again 2026-11-01: still no checkpoint to be seen; the pieces stood 4-6 m from
  the centre among the diner's patio and the woods, and the heading was the straight
  line to the next node, not the asphalt. Changed (60 unit tests, installed, not yet
  seen): a node may carry a `heading` in roads.json (Debug.Mark now logs the
  player's facing: stand mid-road facing along it); a tight layout per tier (Jersey
  barricades narrowing the road, a sandbag nest with the guard post and the flag on
  the right shoulder); `cgf "DPLC:Debug.CheckpointSet"` reloads the JSON files and
  puts the nearest set up again, so the layout is tuned in game by editing
  Data\DPLC\balance.json.
  Seen again: barricades on the road, but the nest fell in the woods on a vanilla
  junk wall. The owner asked for sets that work anywhere without marking each
  spot (2026-11-01). Built (61 unit tests, installed, not yet seen): **the set
  finds its own ground.** `tools/esm/road_pieces.py` lists Fallout4.esm's road
  surface STATs (254, `data/DPLC/road_pieces.json`). `PlanCheckpointSet` (DLL,
  main thread) waits until every cell within 1500 of the node is loaded, reads the
  references within 3000: road pieces give the spot (the nearest centre line, its
  long side as the heading, its width), everything else that stands up (not flat,
  not tiny, not hanging above; trees by the trunk) is an obstacle, including other
  mods' objects. Core `placement.hpp`: the layout (drawn for a road
  `checkpointLayoutHalfWidth` 300 wide each side) is stretched to the real road,
  each piece that would touch something is moved along or away from the road or
  left out, and the nest goes to the left shoulder when the right one is taken.
  Soldiers stand at `checkpointGuardSpots`, the Brahmin at `checkpointBrahminSpot`.
  DPLC.log: "Set plan <node>: refs, road pieces, obstacles; road at ... heading
  ... half width ...; side, pieces left out". Not yet: soldiers and the Brahmin
  still wander off (they walked into the diner); keeping them at the post needs an
  AI package (CK).
  Seen in game: "0 road pieces" at Drumlin Diner. In game, Fallout4.esm statics are
  precombined and never loaded as references (388 loaded vs 652 in the esm within
  3000), so roads and vanilla obstacles now come from the esm, read ahead of time:
  `tools/esm/site_refs.py` -> `data/DPLC/site_refs.json` (per node: road centre
  lines and obstacle footprints within 1500, SCOLs opened into their parts). Road
  kit pieces run along their own x axis through their origin, the asphalt across
  y (rural roads 376 each side; RRoad* are railroads, left out); crossings also
  along y. Obstacles skip ground meshes and plants without collision (Cliff,
  Shrub, Grass, Roots, ...); trees count by the trunk. The DLL adds the loaded
  references that are not Fallout4.esm's own (other mods, workshop builds). Drumlin
  Diner's road runs 155/335 degrees (the old guess was 128). Layouts redone with
  the real sizes (Jersey barricade 128 long, sandbag wall 144): lines of
  barricades close the right lane ahead and the left lane behind; the Bunker
  doubles them. `dplc_cli data/DPLC --set <node> <tier> [building] > set.svg`
  draws a plan from above (roads, obstacles, pieces, guards) without the game.
  The owner's verdict on the first look: the Fortified post was far too thin.
  Not yet: city junctions (Lexington, Boston Common...) have no road kit pieces
  near their map marker; they fall back to the node and its road heading.
  Seen in game: sandbags inside the diner (its walls are thin boxes, the inside
  empty; a nudge jumped through the wall). Changed (61 tests, installed, not yet
  seen): a spot walled off from the road's edge (anything 100+ tall in between)
  is refused; a shoulder piece may step back onto the asphalt's edge when the
  verge is taken (Drumlin has a guard rail on one side, the diner on the other);
  the whole set may slide up to 600 along the same road (never past its end) to
  where it fits best; the CLI draws with the game's road heading.
  Seen in game: the Fortified post on the road at Drumlin Diner (barricades front
  and back, sandbags, flag, soldiers), but the owner found it repetitive (six
  kinds of piece). Owner's choice 2026-11-01: **the look grows with the tier**.
  Built (61 tests, installed, not yet seen): a slot's "form" may be a list, one
  variant picked per site from its id (Jersey barricades 01/02/07/08, barbed wire
  wooden fences, scrap walls), so posts differ but each stays the same. Small
  post: Minutemen scrap (barricades, barbed wire, sandbags, a scrap wall, flag).
  Fortified post: three-barricade lines, a full sandbag nest with the guard post,
  a wooden watchtower (DiamondWatchtower01), a tent. Bunker: the military gate
  (BOSBarricadeWallGate01Open) across the road ahead, concrete military barriers
  (BOSBarricadeBase01Military) behind and around the nest, the shack guard tower,
  watchtower and tent. Spotlights were left out (small fixtures without a mount);
  working turrets later (they must know friend from foe).
  Seen in game: the Diamond City watchtower cannot be climbed ("why bring it if
  you can't go up"), the barbed wire pieces were chain-link fences leaning in
  the grass, and the wrought iron scrap pieces stood in the woods. Owner's rule:
  only pieces a player can use or that stop someone. Now: the settlement guard
  tower (WorkshopGuardTowerFurniture, GuardTower01.nif) instead of the
  watchtower, wooden barricade panels (BarricadePanel01) at the ends of the
  barricade lines, no fences or scrap walls, no tent on the Fortified post.
  Seen in game: the sandbag nest walled up the diner's door ("how do I get in?").
  Now the nest's pieces (the shoulder slots) keep 150 clear of anything 200+ tall,
  so a walkway stays open before every building; the barricade lines on the road
  only must not touch things.
  Seen in game: no guard tower (left out: the sandbags had taken its ground). Now
  the road barricades are placed first, then the biggest pieces, and a missing
  piece weighs by its size when choosing the side and slide. Flags moved next to
  the nest (they were left out far off the road). The airport's military gate
  (1651 wide) fitted at no site in the CLI check; the Bunker uses concrete
  military barriers with barricade lines behind them instead.
  Seen in game: the guard tower stood 14 m off behind the diner (the set had slid
  600 along the road) and, placed by hand with `player.placeatme 192E0`, it sank
  to its platform: GuardTower01.nif reaches 152 below its origin (OBND z -152..88).
  Now the tower slots carry z 152, stand closer to the road (x 600), and a raised
  piece still counts from the ground when checking what it touches.
  Seen in game 2026-11-01: the set's guard tower stands on its legs beside Drumlin
  Diner and the player climbs its stairs to the platform.
- **3D (planned):** the construction convoy in 3D like any convoy;
  at the site, while building: 2-4 Minutemen, a Brahmin, a material pile, half
  the sandbags; finished: the full set by tier. Spawned only near the player and
  deleted after; check for other mods' objects first.
- Owner's decisions 2026-11-01: two separate
  ways. **Chosen:** a holotape order "Build checkpoint" cycles the chokepoints
  (most dangerous first, Pip-Boy marker like order targets), a confirm page names
  the settlement paying and the troops; built from anywhere. "Establish
  checkpoint here" stays (player's own materials). **Automatic** (switch, OFF on
  a new install): picks unheld chokepoints with roads at index 2+, most
  dangerous first, ties by ambush memory; 10 wood + 10 steel + 10 concrete taken
  from the workbench of one of the 5 nearest owned, unoccupied settlements
  (components in junk count); at most 3 automatic checkpoints, 1 per day, 2
  soldiers each, never below 10 soldiers left in the pool; after 7 quiet days
  (index 0) it is **mothballed** (owner's choice over removing it): the
  post stands, soldiers back to the pool, no cover or warning, off the cap; when
  danger returns it is manned again at once with no new materials (if the pool
  has 2 and the cap allows). C.H.A.S.E. never
  touches the player's own checkpoints. CK part H: a main-menu Checkpoints menu
  (next site, build, automatic on/off).
- **Mined roads (idea, owner 2026-11-01, not agreed in detail):** Tucker Memorial
  Bridge (the only Mystic crossing) is mined and its mines respawn. Today its
  roads are just "rubble" (slow). Later: a mined road costs passing convoys a
  little; clearing it (player or troops) lasts until the game resets the area,
  unless a checkpoint holds it (like ghouls drifting back).
- Other mods place their own checkpoints on the same roads (seen 2026-11-01: a
  You and What Army 2 checkpoint next to the Charlestown bridge). The 3D set must
  check for objects already there and not build on top of them (the owner also
  runs Boston Natural Surroundings, which adds trees and plants).
- 3D set spawned from vanilla objects by script (layout table in JSON, deleted
  when the checkpoint falls) after CK part D gives real road coordinates.

### Enemy checkpoints, scuttling, diversions, distant battles (owner's decisions 2026-11-01)
Agreed with the owner (testers start soon; "code what is good and grand, the CK
parts he does himself"):
- **Checkpoints have an owner faction.** Ours and the enemy's are kept apart in the
  simulation (ours: cover, warning, relay, raids as before; theirs: threat).
- **Gunners build checkpoints** with the same system turned around. Early on a few
  (doctrine `postsCalm`, 2) on crossroads inside their own sectors, to defend; when
  the war is tight for them (they lost a sector or fought a battle in the last
  `warTightDays`), more (`postsTight`, 4) and forward, on the roads our convoys were
  hit on, near our settlements. Each post takes a supplying sector: if that sector
  falls the post weakens and is abandoned. Only factions with posts in their
  doctrine build them (Gunners; raiders and super mutants do not).
- **Our convoys meeting one: both.** The route avoids crossroads held by an enemy
  post if the detour costs at most `enemyPostDetour` (1.5) x the time; else it
  pushes through, and the post's threat (`enemyPostThreat` at full strength) makes
  ambushes there likelier.
- **Taking a Gunner post: both.** An order (holotape kind "Post") or the player in 3D
  (all its soldiers dead) takes it: it becomes ours, manned by the survivors (or
  from the pool). The Gunners may blow it up as they lose it (doctrine
  `postScuttle`, 0.5): then nothing is left. To destroy one we took, blow it up.
- **Blowing up our own post:** any time from the holotape; during a raid on it the
  defenders fall back in order (they keep their numbers) and the enemy gets
  nothing. A post of ours lost to the Gunners without that becomes theirs.
- **Distant battles (both):** battles under way off-screen are seen and heard: gunfire,
  explosions and smoke far off in their direction, and vertibirds flying there
  (static models moved far from the player, deleted before he can see their
  rotors stand still). Gunner vertibirds always; ours only when the player has
  vertibirds (the Brotherhood friendly, or the Brotherhood destroyed: Preston then
  gives the Minutemen vertibirds). Real flying vertibirds later, with "Artillery and
  vertibirds".
- **Diversion (feint) order:** a small force fakes an attack on one enemy sector;
  for `diversionHours` the same faction is weaker everywhere else (`diversionShare`
  of its strength drawn off) and attacks less. Factions learn it like a plan: used
  often, it works less.
- **Trenches:** Phase 3 (static fronts; FO4 cannot dig the ground, so trenches in 3D
  would be sandbag lines and earthworks, or new models made by people).
- *Built 2026-11-01 (save v14, 62 unit tests), installed, not yet seen in game:*
  core: `ThreatMap::enemyPosts` (Checkpoint `faction`, `zone`), `addEnemyPost`,
  `stepEnemyPosts` (decay, building by doctrine), `warTight`, route detour in
  `planRoute`, `OrderKind::Post` / `Diversion` with `sendOrder`, battle kinds
  PostAssault / Diversion, `postClearedByPlayer`, `scuttleCheckpoint`,
  `diversionAgainst` (assaults, raids, posts, counterattacks, settlement attacks),
  events 27-31 (EnemyPostBuilt, EnemyPostGone, CheckpointCaptured,
  CheckpointScuttled, DiversionDrawn), CheckpointLost flag = taken over; the
  checkpoints report lists `[ENEMY]` posts. 3D: an enemy post stands in its
  faction's look (`checkpointFactions`: LvlGunnerNoLegendary, Gunner barriers, no
  flag); when the player has killed all its soldiers it is ours (their dead stay
  until he leaves). Distant battles: shell bursts high in the sky (frag and
  Minutemen artillery explosions, harmless up there), a smoke column
  (FXFireMedSmokey01), vertibird passes (static Vertibird01 moved by TranslateTo; if
  the engine will not move it, passes switch off and DPLC.log says so). Holotape:
  CK part I (two order kinds, next own post, blow it up); console meanwhile:
  `cgf "DPLC:HoloMenu.Run" 1 13` (14; 4 4; 4 5), `DPLC:Debug.EnemyPost`,
  `DPLC:Debug.Scuttle`.
  Seen in game 2026-11-01: a Gunner post set up by console at Drumlin Diner stood
  in the Gunner look with its soldiers; the player killed them and the post became
  ours (DPLC.log: the set replaced by ours). Not yet seen: posts built by the
  Gunners themselves, convoys detouring, a post order, a feint, blowing up our
  post, the distant-battle effects.

### Smarter enemies in 3D (agreed: Gunners first)
- Spawn out of sight on the road from their sector and walk in
  (PathToReference), in squads with a leader, in waves.
- Morale in 3D: half dead or the leader dead = the rest fall back.
- New DPLC combat styles (CK, new records only) per role:
  marksman (long range, high ground, relocates after 3-4 shots, falls back if
  rushed), support (suppressing fire from cover at 1500-2500 units, the
  "anchor"), assault (two squads bounding cover to cover, flanking; stop 20-30 s
  when their leader dies), leader (picks the plan, calls the radio for a second
  wave). Raiders: chem-crazed chargers, knife runners, molotov throwers, no
  leader, loot when they break. Super mutants: suiciders, hounds ahead, bulk
  walks in without cover.
- Gunner plans: pincer with overwatch, suppress-and-advance, feint, night
  attack, decapitation (turrets/generators/leader first), siege, heavy weapons.
  They attack the side with the fewest turrets, remember which plans failed,
  and fall back to regroup instead of dying to the last man. Later: Gunners
  demand caps before attacking (writer's lines).
- Script controls where/when/which wave; the game's combat AI does the moving
  under fire (scripting moves mid-fight fights the AI).
- *First part built 2026-11-01 (63 unit tests), installed 2026-11-02, not yet seen
  in game:* in convoy ambushes, settlement defenses and liberations the attackers
  spawn 1800-3200 away on their sector's side (`FactionHome`; creatures all
  round) and are told to attack. Gunners come as a squad from vanilla role NPCs
  (no CK): LvlGunnerBoss leader, LvlGunnerSniper, LvlGunnerSemiAuto,
  LvlGunnerShotgun; with 4+ attackers a third is held back and the leader radios
  it in once half the first wave is down. A group breaks at half dead, or
  (Gunners) when the leader dies: the living get Confidence 0 and run. Gunners,
  raiders and the Forged break; super mutants and creatures never. Those who get
  3000 away regroup in their nearest sector (core `enemyFled`, `fledStrength`;
  half for a rabble). Our convoy guards break when half are down and the escort's
  morale is under 40. Not yet: enemy-post soldiers, CK combat styles per role,
  raider and super mutant special roles, Gunner plans.

### Enemy counters to our plans (agreed)
- Frontal into Gunners/Brotherhood: Fat Man / mines on our line; Flank: a flank
  guard waiting; Night raid: flares; Siege: a breakout; a Feigned retreat they
  have seen: they do not follow.
- Fair: a visible warning first (the nuke carrier, a radio call), killing the
  carrier ends it, once per battle, gated by player level (grenades and mines
  first), by faction (raiders molotovs, mutants suiciders). Spread-out plans
  are hit less.

### Unrest and revolution, our army (agreed: small set first)
- Like 1830 (Paris, Brussels). Agreed first: an **unrest** meter per occupied
  settlement replaces the plain daily chance (time occupied, Happiness);
  uprisings **spread** to nearby occupied settlements only when one wins; our
  army can **send Minutemen** into an uprising under way; part of the freed
  settlers (10-20%) **join the pool**. Built with package B (doctrine
  suppression, reinforcements) so the enemy can answer.
- Caps: spread to neighbours only, one army support at a time, a settlement
  cannot rise again for a week.
- Later: martyrs (reprisals raise unrest nearby), volunteers from our nearby
  settlements, barricades and a three-day fight, agents stirring unrest (may be
  caught), smuggled arms by convoy, timed double attack (outside + inside),
  the enemy pulling troops from its sector to crush an uprising.

### More enemy factions (owner's decisions 2026-10-31)
- Only 4 sectors exist today (Phase 1 placeholders). More sectors need only the
  LCTN id (`help <name> 4` in the console); a debug command will log the
  Location's map marker position so centres become real coordinates.
- **Feral ghouls** (agreed): an infestation, not an army. They ambush convoys but
  carry nothing off (cargo stays on the road, recoverable), never counterattack
  or occupy, drift back into a cleared sector over time (a checkpoint stops it),
  more ambushes at night, Glowing Ones raise the danger and hurt escort morale.
  Lexington is really ghoul ground (Super Duper Mart). Decided 2026-10-31: both,
  split by ground: the `lexington` sector becomes ghouls (town centre), `corvega`
  stays raiders (the plant and the town's edge); roads through town meet both.
  Talking ghouls (Goodneighbor) are neutral.
- **Mirelurks** (agreed): same system as ghouls, on coastal and river roads;
  nests multiply unless destroyed.
- **Deathclaws** (agreed): no sector; a rare roaming threat on any road, very
  dangerous.
- **The Forged** (agreed): raiders of Saugus Ironworks with fire weapons (burnt
  cargo). The owner's idea fits the existing assault + sweep: an ordered assault
  takes the sector, the sweep kills their generic fighters as the player walks
  in (interior cells too, while the sweep is open), and Slag (unique, never
  swept) is left for the player to finish; with him dead the base is broken.
- **Triggermen**: cut (the gang is finished once Vault 114 is done).
- *Built 2026-11-01 (save v15, 63 unit tests), not yet seen in game.* The owner
  approved the list of places (all, the doubtful ones too). zones.json: ghouls at
  Lexington (Super Duper Mart; Corvega stays raiders), Malden (Malden Center,
  Medford Memorial, Med-Tek), Wildwood Cemetery, Mass Pike Tunnel, Kendall
  Hospital, Mass Bay Medical Center, Revere Beach Station, National Guard Training
  Yard, Croup Manor, Egret Tours Marina, Kingsport Lighthouse, the Glowing Sea,
  Milton General Hospital; mirelurks at Murkwater, Nahant, Spectacle Island,
  Coastal Cottage, the Charles River; a roaming deathclaw sector; the Forged at
  Saugus Ironworks (lair node `saugus_lair`, LCTN 0x42193, roads to Lynn and the
  National Guard yard). Doctrine fields (balance.json): `infestation` (no
  counterattacks, settlement attacks or posts; the beaten convoy's cargo stays on
  the road and is put in a bag when the player comes near; a taken sector creeps
  back at `driftPerDay` to `reinfestAt` unless a post of ours stands in it, event
  32 ZoneReinfested), `nightMult` (ambushes from `nightFrom` to `nightTo`),
  `growthPerDay` (mirelurk nests), `glowingChance` (a Glowing One: attack x
  `glowingAttack`, escort morale - `glowingMorale`, one spawned in 3D), `burnShare`
  (the Forged burn half the cargo), `roaming` (deathclaws move every `roamHours`
  within `roamRange`, really there `roamPresence` of the time; never an order
  target). 3D enemies from Fallout4.esm without CK: LvlFeralGhoulNoLegendary,
  LvlMirelurkAll, LvlDeathclaw_LevelGated (one), LvlForgedAggro. Not yet: the
  Forged lair has no boss chest (`form`), so cargo they keep stays in the ledger.
- **Gunners Plaza** (owner's decision 2026-11-07): the Gunners' main base, a
  strength-5 sector (`gunners_plaza`, lair node `gunners_plaza_lair` at the map
  marker, LCTN `GNNLocation` 0x291CE: the game names it "GNN", so the objective
  reads "C.H.A.S.E. target: GNN"; roads to Cutler Bend and West Roxbury Station).
  With Sim Settlements 2 Chapter 2 or later installed it is left out (that mod uses
  the place); without SS2, or with Chapter 1 only, it stays. Built as a general
  switch: a zone with `"skipWith": "Plugin.esm"` (or `"Plugin.esm|0xID"` for one
  record) is left out (no threat, no orders, not in reports, no regrouping there)
  while that plugin is loaded; the Controller checks it on every load
  (`CheckModGates`, DPLC.log "Mod gate ..."). SS2 Chapter 2 is its own file,
  `SS2_XPAC_Chapter2.esm`, and `SS2_XPAC_Chapter3.esm` has it as a master (read
  2026-11-08), so the Plaza's gate is `SS2_XPAC_Chapter2.esm`.
- Later: Rust Devils only if Automatron is installed; Children of Atom;
  Nuka-World and Far Harbor factions (outside the Commonwealth).

### Army-wide morale (later)
- Today morale exists per battle and per escort. Later: a streak of wins or
  losses moves the whole army's morale.

### Artillery and vertibirds (later, in this order)
- Creeping barrage in the sim (needs guns in range, uses shells, the enemy
  learns to spread out); then artillery in 3D (vanilla artillery explosions,
  smoke warning first, friendly fire possible).
- Vertibirds for the Minutemen only after the Brotherhood is destroyed:
  salvaged and repaired (materials, fusion cores, a pilot); fast
  reinforcements and air support in the sim; can be shot down (all aboard
  lost). 3D vertibirds last (CK, heavy testing).

## Talk of 2026-11-08 (owner and his team; nothing here is built yet)
Bugs found in game that day are listed in the session notes
(`2026-11-08_mass_bay_assault_bugs.md`, items 1-12). First to fix: the CTD on the
Assault page / Next target (the native `LocationMarker` reads
`BGSLocation::worldLocMarker`, probably the wrong offset on 1.11.240: stop using
it; always place our own marker at the lair node or the sector centre; owner
agreed, still dynamic), then soldiers vanishing in front of the player (hand
the marching column over to the 3D battle; never delete men in view), Mass Bay
is Gunner ground and USS Riptide is raider ground (not ghouls / mirelurks), and
the Pip-Boy quest text not refreshing when the target changes.

Agreed:
- **Garrison by number (owner: do option 1 first):** a holotape item opens a
  Message showing "<Place> garrison: N (reserve: M)" with buttons -10, -1, +1,
  +10, All, Done; Done moves the soldiers (`assignGarrison` /
  `assignSettlementGarrison`, already in core). Needs one new MESG (CK part).
  A slider or typed number comes later with the War Map UI.
- **Settlers' barricades (uprisings), CK way chosen:** in an uprising the settlers
  throw up a barricade (3D set from vanilla junk: car wrecks, tyres, furniture,
  crates, planks, sheet metal, sandbags, flags) across the road or entrance facing
  the occupiers' home side, with gaps to walk through. The settlers **stay behind
  it and fire from it** (a new AI package in the CK: hold within a radius of the
  barricade marker, use cover, shoot from there; on a quest alias, new records
  only) while the player or our army fights. **They come out when they see we
  are winning** (e.g. half the occupiers down, or our side clearly ahead: the
  package condition is cleared and they charge). No one comes: the uprising ends
  by the existing rules (crushed: the occupiers storm the barricade). A longer
  uprising grows the barricade (the agreed "three-day fight"); wrecks stay a while
  after a win, then are deleted. CK steps to be written in docs/CK_SETUP.md.

Proposed, the owner liked them; to be written up with numbers for the team:
- **War costs things:** an armory (each new soldier needs a weapon kit; the dead
  lose theirs) and supplies used per battle (ammo, food, medicine) from a war
  stock fed by our Brahmin convoys to the front, which can be ambushed.
- **Taking a lair pays:** salvage (weapons, ammo, scrap to The Castle, different
  per place), freed captives as recruits, trade routes on safe roads, a main
  base taken breaks the faction (Gunners Plaza), local gains (a bridge, high
  ground).
- **The General delegates:** a quartermaster (supplies, ammo runs), front
  commanders with a stance (attack / hold / fall back) and a character, automatic
  garrison spreading, a morning report from C.H.A.S.E.; every one can be switched
  between "the system does it" and "I do it".
- **Soldiers rise in rank:** a roster of notable soldiers (a few per army, a few
  dozen in all, in the co-save); experience from surviving and winning battles and
  from real kills in 3D; Private -> Corporal -> Sergeant -> Lieutenant -> Captain
  (better morale, leadership, gear); Captains can become front commanders; death
  is final. Names drawn at random from lists of common first names and surnames
  (data in data/DPLC, canon names left out; owner: random names are fine).
  Nicknames by the writer later, optional. Must fit the escort rank rule.
- **HOI4-style War Map (owner's wish):** provinces coloured by owner, armies push
  the line province by province, a withdrawal lets the enemy flow back. Steps:
  province layer and front orders on the holotape first, then a view-only map
  (Scaleform UI via F4SE), then clicking/dragging orders. Art brief:
  docs/art/WAR_MAP_ART_BRIEF.md (the mod draws provinces; artist gives the base
  map, textures, icons).

### Built 2026-11-11 (owner: "do it all at once"; installed? see Status), not yet seen in game
- The 2026-11-08 bugs: our own markers only (no `LocationMarker`), Battles page
  marks the target and says where the army is, quest text refreshed on send /
  battle pick, the marching column joins the 3D battle, the living stay after a
  fight until out of sight (`Linger`), Mass Bay = Gunners, USS Riptide = its own
  raider sector, Charles River mirelurks moved upriver.
- 3D plans: Flank (second group from a side after 30 s), Encircle (ring, no
  rout), Ambush (hidden, springs after 20 s or when they notice), Hit and Run
  (pulls out after 60 s or a third of them dead; won if they lost more), Feigned
  Retreat (fall back after 20 s, second line turns on them when they chase),
  Night Raid (at night only: they have not seen us), Siege (ring 30-36 m out,
  breakout attempts every minute). A READY enemy (familiarity roll, or a trick
  that backfires) answers: flank guard, ambush read, no chase, alert camp.
  Barrage is still fought as Frontal in 3D (waits for the shells work).
- Battle notes: every round carries one line of what happened (`battleNote`,
  direction from our nearest settlement), shown with the reports and on the
  Battle page; `reinforceBattle` (+5 from the reserve, our attacks and sector
  defenses only, not in 3D).
- Held sectors: garrison (up to 6) and a small camp (flag, sandbags) appear near
  the lair when the player comes within 40 m; a respawned lair with a garrison
  is swept instead of being a counterattack (`lairFoundRespawned`).
- DPLC.log keeps the last 3 runs (DPLC-1..3.log) with the start time.
- Holotape option 1 (needs CK part J): Order page and Battle page where every
  button shows the whole page, back/forward on targets, plans and battles,
  commander on the page, troops by 5, the target list re-read each time; the
  Garrison box (-10/-1/+1/+10/All/None/Next place/Done). After part J:
  QUEST_VERSION 6.
- Placeholder War Map images by code (`tools/art/placeholders.py` ->
  art/placeholder/, owner's OK), same names as the art brief. Removed later the
  same day (owner: they looked machine-made): the War Map will use the game's own
  Pip-Boy map and icons, loaded at run time; the artist draws only what is missing.
- Gunners Plaza still listed with SS2 Chapter 2/3 (seen 2026-11-10): the log
  showed no gate line; diagnostics added (DPLC.log "Mod gates: n"), cause not found.

### Built 2026-11-11, second batch (owner: "do every one of them at once"), installed, not yet seen in game
- **Gunners Plaza with SS2 fixed for real:** loading any save rebuilt the zones
  without `skipWith`; kept now (test).
- **Distant battle effects** now trigger from 2500 out (the player walking up
  hears and sees it), land inside loaded cells, artillery bursts lower;
  DPLC.log "Distant battle effects". **Barrage in 3D**: 2-6 real shells on their
  positions, then our men go in. **battle3DMax** (balance.json, 12, 4..25).
- **Army cap**: 40 per recruiting settlement, never below 200; **the enemy grows
  with us** (x 1 + 0.5 per 200 above 200, at most x3).
- **Arsenal** (save v17): weapon kits (start 60; soldiers without kits fight at
  40%; the fallen lose 60% of theirs) and supplies (start 300; 0.05 per soldier
  per battle hour; none left = outOfSupply), fed by cargo delivered to The
  Castle (a weapon = a kit, 20 rounds = 1 supply, an aid item = 2). **Salvage**
  when a sector is taken (doctrine: weapons, supplies, freed captives join).
- **Enemy plans** when they attack us (assault, flank, swarm, siege,
  infiltration; doctrine `plans` weights; their spies favour infiltration);
  picked when announced, **known in advance** with a manned checkpoint within
  8000 or recon (a "Scouts: ..." notice); each plan's edge against our defense
  plan; the first round's note names it.
- **Named soldiers** (save v18): one per 10 of our army (5..60), random names
  from data/DPLC/names.json; up to 3 go with each real battle (their ranks
  steady the men), xp for surviving, winning, being outnumbered; Pvt. -> Capt.;
  the fallen are announced. (No names over heads in 3D: CommonLibF4 has no safe
  rename.)
- **Spies**: recon (intel 3 days), sabotage (their strength cut for a while),
  agitation (an occupied settlement rises 3x more), disinformation (their
  reading of our plans fooled), assassination (their sector x0.75), counter-
  intelligence (their spies down). Success by mission and rank; failed agents
  may be caught. **Their spies** (rising slowly) sometimes knew we were coming.
  A **disguised agent** (their model, never hostile to the player) stands at
  the target while a mission runs and the player is near; armband and marker
  wait for a later CK part.
- **Delegation**: front commander stance (off / attack: sends armies on its own
  every 12 h with 40% of the reserve at the weakest sector next to our ground /
  hold / fall back: pulls out garrisons that cannot hold), automatic garrisons
  (8 on the front, 2 in the rear), **morning report** at 07:00 (a message box).
- **Provinces**: a 32x32 grid (provinceSide) over the map; owners creep with the
  front (a cell changes next to one already held by the new owner). The War Map
  screen itself (Scaleform) is not built.
- **Rear camps**: near a crossroads in a frontline sector we hold, a camp
  (tents, flag, sandbags, 2 Minutemen); near one in a Gunner sector next to our
  ground, their camp with 2 guards. **Settlers' barricade** in an uprising or a
  break-out: settlers walked back behind it, they charge out when 3/4 of the
  occupiers are down (a CK package would hold them better: later part).
- Holotape: CK part K (Command menu: morning report, named soldiers, army and
  arsenal, front commander, automatic garrisons, spy mission/target/send);
  console `cgf "DPLC:HoloMenu.Run" 7 <n>` until then.

### Built 2026-11-11, third batch: relief armies, feints, quartermaster (save v19, core/src/war3.cpp), not yet seen in game
Owner's questions that day: does a Gunner sector get help when our attack drags on;
do enemies feint; does the General have to haul supplies himself.
- **Relief armies**: after `reliefAfterRounds` (3) rounds of our assault or
  liberation, another sector of the same faction within `reliefRange` (40000) may
  send `reliefShare` (30%) of its men (doctrine `relief`: chance per hour; Gunners
  0.25, Brotherhood 0.3, super mutants 0.1, raiders 0.08, the Forged 0.05,
  creatures never), at most `reliefMax` (2) per battle, marching `reliefSpeed`
  (12000/h). A manned post of ours within 10000 of the sending sector, or recon on
  it, sees them leave ("Scouts: ..."); on arrival they join the battle (+morale) and,
  in 3D, come in from that sector's side. While they are away their own sector is
  that much weaker (our assaults and raids there meet fewer men). The Battle page
  shows "Enemy help on its way".
- **Enemy feints** (doctrine `feint`: Gunners 0.3, Brotherhood 0.25; raiders,
  mutants and creatures never): an attack announced as usual but with
  `feintPower` (30%) of the men and low morale (they shoot a while and fall back);
  `feintDelayHours` (3) later the real attack hits another sector of ours (taken
  from that faction) or a settlement within `feintRange`, with `feintWarning` (50%)
  of the usual time to answer. Their spies help them pick our weakest place.
  Seen through with a manned post near the feint or recon on the striking sector
  ("Scouts: only a few of them. It may be a feint."). Otherwise automatic
  garrisons take the bait: half the real target's garrison goes to the feint.
  **They learn**: going there in person, answering Defend or sending reinforcements
  to the feint makes the next feint likelier (+0.15), ignoring it less likely (-0.1).
- **Quartermaster** (holotape Command item 9, CK part K; off on a new install):
  about every `supplyRunHours` (48), sooner when the arsenal's supplies fall under
  `supplyRunLow` (60), up to `supplyRunOrigins` (2) settlements with the safest
  roads to the arsenal (The Castle) each send a convoy with `supplyRunEscort` (4)
  soldiers. It packs the workbench's food, drink and chems (Potion forms) above
  `supplyRunKeep` (50%) of each stack; weapons, armor and ammo are never taken. The
  convoy is a normal one: it can be ambushed and raised by SOS, and its cargo feeds
  the arsenal on delivery.

### Built 2026-11-12: checkpoint size, posts anywhere on a road, sites (save v20, core/src/war4.cpp), not yet seen in game
Owner's answers that day: size free with advice and a warning; posts anywhere on a
road, the enemy too; every Commonwealth place gets a role from lore (outside only);
development dynamic; all five counterweights; layouts by the game, the owner's own
for the places he cares about (option C).
- **Checkpoint size**: Checkpoints menu item 6 `Size: next` (CK part O) cycles advised
  / each tier; the site page shows the advised size, warns when the choice is smaller
  ("Likely overrun") or bigger (costs more). `DispatchBuild` takes the tier.
- **Posts anywhere on a road**: "Establish checkpoint here" marks the spot: an
  existing crossroads within `roadsideGap` (1500), else a new node on the nearest road
  within `roadsideReach` (900), joined to both ends of that road (the road stays, so no
  index shifts). It then is the chosen site (size, build by convoy). Enemies put a post
  on a road (not a crossroads) with chance `enemyRoadside` (0.35), on the stretch our
  convoys were hit on when the war is tight. Added nodes are saved first in the save
  and dropped on loading a save without them.
- **Sites**: `data/DPLC/sites.json` (tools/esm/sites.py): all 310 Commonwealth map
  markers with a role from their map icon and lore: town 63, depot 42, watch 37,
  factory 25, base 17, hospital 14, foundry 1 (Saugus Ironworks), none 111 (workshop
  settlements, faction homes, quest places, vaults, nature). Gunners Plaza keeps its
  SS2 gate. Who holds a site follows the War Map provinces (creatures build nothing).
  Ours grows `siteGrowthPerDay` (0.6) stages a day x safety (threat, no battle within
  6000) x supply, up to 3; each stage takes one soldier from the reserve (they count in
  the army) and `siteSupplyPerStage` (0.4) supplies a day x difficulty; without supplies
  it runs down. Theirs grows `siteEnemyGrowth` (0.4). Changing hands resets it (half our
  staff comes home).
  - What a stage gives: town recruits and supplies; factory kits (foundry double, plus
    supplies); depot supplies and counts as home for supply; base: defense of sectors
    within 20000 and morale for battles there; hospital: 8% of the fallen of battles
    within 25000 come back (max 30%); watch: intel on sectors within 20000 (their plans,
    feints and relief armies seen).
  - Counterweights: upkeep (soldiers, supplies); their attacks come more often near our
    developed sites (+10% per stage); their developed sites make their attacks stronger
    (+3% per stage, max x1.5); time to develop; `difficulty` in balance.json (x enemy
    troops, x upkeep).
  - 3D: near a developed site, outdoors, its look goes up (one at a time): the owner's
    layout from sites.json `pieces` if any (record with `cgf "DPLC:Debug.SitePiece"
    "<form>"`, the line goes to DPLC.log), else by role and stage from vanilla pieces
    (tents, cots, sandbags, fires, shelters, our flag) and people (Minutemen, settlers
    without workshop scripts); an enemy site gets barricades, shelters and guards.
  - Notices: ours growing and places changing hands (two per tick, then a count); the
    morning report counts places.

### Fixes from play 2026-11-12 (save v21), not yet seen in game
- **Crashes after sweeps** (Lexington, Kendall: DPLC.log stopped right after "Sweep ...
  to kill", never reached "Sweep killed"): feral ghouls (ActorTypeFeralGhoul), anyone in
  furniture (ambush poses) and creature sectors are now taken away (disabled), never
  killed; sweeps run every third tick and log only changes.
- **Objective names**: a sector with no Location of its own takes the Location of a
  place in it (sites.json "location", from the marker's LCTN or its cell) before the
  nearest node's (Riptide and Kendall showed "Hangman's Alley").
- **Captives** (owner): Gunners, raiders and the Forged give up instead of being shot:
  those near the fight when their group breaks, all still alive near it when we win,
  the game's own included (no vanilla enemies left to hunt). They leave their factions,
  stand still, our men stop firing; the sector nearby gets them as captives (sites grow
  x 1 + 0.15 per captive, at most x2; 5% slip away a day; freed if it falls; save v21);
  the held camp shows up to four at work (vanilla hammer and broom furniture).
- **Encircle** spreads our men evenly all round (Mass Bay had open sides).
- **Plans in 3D** stop once every enemy is down (a feint fell back after the ghouls died).
- **Raids and feints** are offered only against armies, not creatures (hit and run on
  Wildwood did nothing: ghouls have no supply train); SS2-gated sectors are no longer
  offered as targets.
- **FPS**: fewer distant bursts, no wall flames, fewer plumes, sweeps every third tick.
- **Logs**: build convoys (sent or refused, and why), checkpoints building/ready,
  convoys raided/cancelled.

## Open questions for the owner
- (2026-11-08) Which Gunner overhaul / rename mods to check for compatibility
  (send names; a mod that moves the Gunner base can use a `skipWith` gate).
- The Institute counts as hostile whenever its faction is the player's enemy,
  which may be early in the game (round 4).

## Status
- CK parts F and G done 2026-10-31 (esp checked, backed up in esp/); QUEST_VERSION 4.
  Code done, installed, not yet seen in game (54 unit tests): Liberate objective
  (20) lists occupied workshops; map markers renamed `<Name> - OCCUPIED` (DLL,
  reapplied on load); Defend objective (30) on answering Defend, completed when
  held, failed when it falls; arriving in time spawns the attackers (3-8, from one
  side) and that fight decides, leaving early hands the rest to the sim. In game
  2026-10-31: crate lists only owned unoccupied settlements (all 29 Commonwealth
  settlements in roads.json), delivery Slog -> Finch Farm works, Warwick occupied
  and its liberation fight seen (settlers/turrets help: package A will fix).
  Seen in game 2026-10-31: the Liberate objective lists the occupied settlement and
  the Pip-Boy map shows `Warwick Homestead - OCCUPIED` on the first load. How: the
  Location and the workshop's `myMapMarker` names are changed in memory (not
  saved; reapplied on load) and the Pip-Boy's copied marker name is changed in
  place (PipboyMapData.travelLocationsMarkers -> "Name", vtable-checked). Do NOT
  rebuild the Pip-Boy map data (DoClearData + Populate froze the Pip-Boy).
  Defend seen in game 2026-10-31 at The Castle: menu → Defend → objective, gunners
  (one legendary) came in from one side, all dead → "The Castle held" and
  "Completed: Defend The Castle". Failed Defend seen 2026-10-31 at Finch Farm (no
  garrison, so the sim battle ended in its first round): "Finch Farm has fallen",
  "Failed: Defend Finch Farm", Pip-Boy `Finch Farm - OCCUPIED`. Cosmetic: the
  notification "Battle #1 begins" showed after "has fallen". Not yet seen: leaving
  a Defend fight early.
  Package A built 2026-10-31 (save version 9, 55 unit tests), not yet seen in game:
  settlers locked up and turrets off during the 3D liberation fight, break-out
  roll, off-screen uprisings. Test at Finch Farm (occupied in the owner's save).
  Seen 2026-10-31: `DPLC:Debug.Uprising "finch_farm"` liberated at once (the first
  version decided uprisings instantly); the owner then asked for uprisings as
  battles in rounds the player can join (built, not yet seen in game).
  Lair sweep: first version missed (it waited for the player to stand inside the
  lair's Location; at Corvega he stood in "Lexington" and the sweep was marked done
  with nobody killed). Now it starts when the lair's cells load. Seen working by
  hand 2026-10-31 (`Debug.Sweep` at Corvega: 19 alive inside, 19 killed, none
  named or in quests). Automatic sweep seen working 2026-10-31 at Corvega (all
  generic raiders dead on arrival). The long hunt was a binding bug: `BIND(LairNeedsSweep)`
  had been glued onto a comment line, so the native was unbound and Papyrus got
  False; found with the Papyrus log (now enabled in Fallout4Custom.ini, backup
  `Fallout4Custom.ini.dplc-backup`). Check that every native in Plugin.psc is bound
  after editing the BIND list.
- Settlements + lair sweep code done 2026-10-31, installed, not yet seen in game
  (save v8, 53 unit tests). No CK change needed. Console: DPLC:Debug
  SettlementAttack / Occupy / Liberate / SettlementGarrison. In-game checks to do:
  occupied settlement drops off the crate list; walking into it spawns occupiers;
  an assault-taken lair is found with its generic enemies dead.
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

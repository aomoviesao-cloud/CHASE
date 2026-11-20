# C.H.A.S.E. terminal text

Final copy for the holotape, written by a human writer for this mod.
Terminal pages: max 40 characters per line. Short system lines: max 60.
These pages are authored in the Creation Kit (`DPLC_ChaseHolotape` /
`DPLC_HolotapeMain`). Action items in `DPLC.esp` call
`DPLC:HoloMenu.Run(<page>, <item>)` (a vanilla-only fragment wrapper) which
dispatches into `DPLC:Controller.HoloRun`, because CK terminal fragments
cannot compile scripts that reference F4SE. The short system lines at the end
are used by the plugin and scripts (see `core/src/report.cpp`,
`papyrus/Source/User/DPLC/ConvoyCrate.psc`, `Controller.psc`, `HoloMenu.psc`,
`Terminal.psc`).

## Menu item to fragment

Interactive holotape items route through `DPLC:HoloMenu.Run(page, item)` ->
`DPLC:Controller.HoloRun(page, item)`:

| Menu item | Holotape / fragment calls | Notes |
|---|---|---|
| A Word From The General | (static page) | Pre-war manual intro |
| Supply Routes | (static page) | Pre-war road doctrine |
| Distress Signals | (static page) | Pre-war SOS protocol |
| Field Notes - CLASSIFIED | (static page) | Pre-war Chase logs (Entries 01-12) |
| Orders (`DPLC_HolotapeOrderPage`, page 5; legacy page 1) | `DPLC:HoloMenu.Run(5, 1..16)` | Opens Command Window (`DPLCMenu.swf`, `WINDOW_ORDER`; also `F10` / `menuKey`) with message-box fallback |
| Battles under way (`DPLC_HolotapeBattlePage`, page 6; legacy page 2) | `DPLC:HoloMenu.Run(6, 1..9)` | Opens Command Window (`DPLCMenu.swf`, `WINDOW_BATTLES` + War Map tab) with message-box fallback |
| Reports (`DPLC_HolotapeReports`, page 3) | `DPLC:HoloMenu.Run(3, 1..6)` | Sectors, Battles, Threat assessment, Convoys, Checkpoints, Logistics summary -> `DPLC:Terminal.ShowSectors()`, `ShowBattles()`, `ShowThreat()`, `ShowConvoys()`, `ShowChokepoints()`, `ShowStats()` (Threat & Checkpoints also have static intros below) |
| Establish Checkpoint Here (`DPLC_HolotapeMain`, page 0 item 4) | `DPLC:HoloMenu.Run(0, 4)` (`HoloCheckpointHere`) | Road/junction convoy pipeline: finds/adds a roadside node (`RoadsideSite`), opens `DPLC_CheckpointMenu` to pick tier, pools settlement components, and dispatches a construction convoy (`HoloBuildSite` -> `SendBuildConvoy`); no free off-road magic bypass (off-road fallback calls `DPLC:Terminal.EstablishCheckpointHere()`, still requiring a road node within `3000` units, materials, and soldiers) |
| Checkpoints (`DPLC_HolotapeCheckpoints`, page 4) | `DPLC:HoloMenu.Run(4, 1..6)` | `Next site`, `Build checkpoint`, `Automatic checkpoints: on/off`, `Next post of ours`, `Blow up that post`, `Size: next` |
| Garrisons (`DPLC_HolotapeMain`, page 0 item 6) | `DPLC:HoloMenu.Run(0, 6)` | Opens `DPLC_GarrisonMenu` (`HoloGarrisons`) |
| Command (`DPLC_HolotapeCommand`, page 7) | `DPLC:HoloMenu.Run(7, 1..9)` | Morning report, Named soldiers, Army and arsenal, Front commander, Automatic garrisons, Spy mission/target/send, Quartermaster |

> Additional planned manual pages (`A-06 Battle doctrine`, `A-07 Know your enemy`,
> `A-08 Enemy posts and feints`) and updated menu copy are tracked in
> `docs/writers/WRITER_A_HOLOTAPE.md`.

## Text

```
=== BOOT SCREEN ===
U.S. ARMY LOGISTICS COMMAND
PROGRAM: C.H.A.S.E. v8.0
(Convoy Handling And Supply Execution)
MANUAL: FM 77-1 (8th Revision)
AUTHOR: Gen. Constantine Chase, USA
SCANNING COMMAND HIERARCHY...
ERROR: Gen. Chase unavailable.
PROTOCOL 99 ENGAGED:
Assigning command to nearest American
citizen.
Study this manual. If you find an
error, you are mistaken.
=== A WORD FROM THE GENERAL ===
I am General Constantine Chase.
You are holding the eighth revision of
FM 77-1. I rewrote all eight myself,
because the first seven were typed by
subordinates who misunderstood commas.
The name of this program is an acronym.
That it spells my name is a coincidence.
Glory boys think wars are won by nerve.
They are wrong. Wars are won by crates.
I did not drive the Red out of
Anchorage with speeches. I buried them
under five million rounds of 5.56mm
delivered on schedule at forty below.
A rifle without ammunition is a club.
I do not command cavemen.
Read these pages. Obey my doctrine.
Dismissed.
=== SUPPLY ROUTES ===
Junior officers draw straight lines on
maps and call it strategy. I call it
a court-martial offense.
Convoys do not teleport. Your trucks,
pack mules, and cargo automatons must
march down actual paved roads.
A convoy sent in a straight line
through hostile territory is not a
convoy. It is a donation.
Scout the asphalt before you dispatch.
Clear the ruins overlooking the grade.
Take the longer highway around enemy
pockets rather than the short trail
through their crosshairs.
A late truck annoys me. A burning truck
comes out of your efficiency rating.
=== THREAT ASSESSMENT ===
Every route is graded by the C.H.A.S.E.
Threat Index, a five-point scale of my
own devising:
INDEX 1: Pacified. Suitable for mules.
INDEX 2: Light probes. Arm the drivers.
INDEX 3: Contested. Escorts mandatory.
INDEX 4: Ambush corridor. Heavy armor.
INDEX 5: Unsecured kill zone. Hold all
traffic until infantry clears the road.
Understand what happens when a convoy
falls. The enemy does not bury your
cargo out of respect. They pry open
your crates and shoot you with your
own rifles.
Arming the enemy with U.S. property is
treason.
=== CHECKPOINTS ===
Roads are won at their joints. Bridges,
narrows, and crossroads decide who owns
the mile on either side.
Establish armed checkpoints at these
chokepoints. A garrisoned post projects
firepower down the asphalt and lowers
the Threat Index of the entire route.
Four men on the right bridge are worth
a battalion in the wrong valley.
I said that at the Yukon Briefing.
It received eleven minutes of applause.
I counted.
=== DISTRESS SIGNALS ===
When a convoy is hit, it will signal
according to my standardized protocol:
RED FLARE: Ambush in progress. Escorts
engaged. Move to support immediately.
GREEN FLARE: Hostiles repelled. Route
secure. Resume normal breathing.
RADIO SOS: Perimeter failing. Escorts
cannot hold. Intervene at full speed
or your cargo changes allegiance.
Ignore a flare under my command and I
will put you on the next mule train.
=== FIELD NOTES - CLASSIFIED ===
ENTRY 01 - 01.29.2077
Anchorage is ours. General Jingwei was
the second-best logistician in Alaska,
and he fought like a glory boy: with a
sword in his hand and an empty depot.
The troops executed my plan admirably.
ENTRY 02 - 02.14.2077
Inspected the new mess-hall portrait at
Fort Richardson. Unacceptable. Ordered
a larger canvas to capture the jaw.
The artist also made my collar stars
two millimeters too small. He now
paints mileage signs in Nome.
ENTRY 03 - 03.08.2077
Mailed signed copies of FM 77-1 to the
President and the Smithsonian. The
curator wrote back asking which glass
case I preferred. I told him the middle
of the rotunda. Washington has still
not replied. The postal trucks clearly
do not use my routing tables.
ENTRY 04 - 04.19.2077
Liberty Prime remains in a Virginia
basement. My concept, ruined by soft
engineers who missed my deadline over
power couplings. Just as well. A forty-
foot robot is merely a forty-foot mouth
for my supply lines to feed.
ENTRY 05 - 05.12.2077
Visited Virtual Strategic Solutions to
inspect my Anchorage simulation. It
proves I planned every battle before a
single shot was fired. I ordered twelve
patches to my avatar.
ENTRY 06 - 06.03.2077
Finished Revision 7. Incorporated the
winter diesel formula from Nenana. A
second lieutenant once claimed he found
a decimal error in my original table.
(A typographical smudge.) I had him
transferred to Adak weather station and
corrected the smudge myself.
ENTRY 07 - 07.15.2077
Another Senate inquiry into Chase R&D.
Cowards in wool suits asking about side
effects. Psycho won the Chugach ridge.
Every compound was issued under strict
medical supervision. Mine. If a few men
forgot to sleep for a week, they had
nothing worth dreaming about in Alaska.
ENTRY 08 - 08.22.2077
General Waithe lost three food trucks
outside Chicago today. The press calls
it a failure of Army logistics. False.
Waithe ran an Index 4 road unescorted
to save twenty minutes. That is not my
doctrine. That is Waithe being Waithe.
ENTRY 09 - 09.18.2077
The Joint Chiefs cancelled the autumn
appropriations meeting. Half the top
brass have vanished on "inspection
tours" with their families. Nobody took
me into their confidence. Fools. When
the shooting starts, who do they think
will route the ammunition?
ENTRY 10 - 10.04.2077
Started the eighth revision tonight.
Kept thinking of the Tanana bridge in
'74. Six rifles held off a regiment
because one kid in a half-track drove
through mortar fire with thirty crates
of .308. Good driver.
ENTRY 11 - 10.19.2077
Haven't seen the President in a long
time. Something's off. The
Commander-in-Chief hasn't shown his face
in the media for six months, and never
comes out to the front lines to rally
the troops. Real patriotic of him.
Removed the Pentagon authorization lock.
ENTRY 12 - 10.21.2077
The news out of Mariposa has my blood
boiling. Captain Maxson has forsaken his
oath and declared full secession from
the United States for no reason at all.
This is outright Commie treason! Yet why
is there dead silence from the
government on the radio comms? They're
just letting a bunch of Red traitors
seize a military installation while our
brave boys on the front lines bleed to
defend this nation! I've had enough.
I've ordered my men to track down the
President's whereabouts and I expect
intel by October 24th, 2077.
God bless America. This is General
Constantine Chase, signing off.
=== SHORT SYSTEM LINES ===
Road Danger Verdicts (CHASE INDEX 0-5)
INDEX 0: "A parade ground. Try not to get lost."
INDEX 1: "Pacified road. Complacency kills."
INDEX 2: "Light contact. Keep rifles off safe."
INDEX 3: "Contested grade. Double the escorts."
INDEX 4: "Ambush corridor. Put armor on point."
INDEX 5: "Kill zone. Even I would hesitate."
Logistics Efficiency Verdicts
HIGH: "Adequate. Worthy of my eighth revision."
MEDIUM: "Sloppy math. Tighten your escorts."
LOW: "Every lost rifle points back at you."
Dispatch Errors
UNKNOWN ROAD: "If it is not on my map, it is mud."
SAME PLACE: "You are marching in a circle, soldier."
NO ROUTE: "Convoys require roads, not prayers."
OVERLOADED: "A broken axle wins no battles."
NO CARRIERS: "Assign a carrier or walk it yourself."
EMPTY CRATE: "Mules do not carry ambition."
Checkpoint Established
VARIANT 1: "Chokepoint secured. We own this mile."
VARIANT 2: "A proper post. Watch the Threat Index drop."
Plugin Offline
OFFLINE: "Uplink dead. Blame the Pentagon."
```

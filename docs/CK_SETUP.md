# Creation Kit setup, step by step (TESTING.md Level 3)

Step-by-step guide for the project owner. Button, menu and ID names are written
exactly as the Creation Kit (CK) shows them.

Do one part at a time and test it in game before moving on:

- **Part A: quest `DPLC_Controller`.** The system runs on its own (no typing Tick)
  and an SOS shows on the map. CK work is only a quest, no cells.
- Part B: the convoy crate (ConvoyCrate), buildable in a workshop.
- Part C: the C.H.A.S.E. holotape (orders, battles, reports). Plain system text
  for now; the writer's pages (`docs/CHASE_TERMINAL.md`) go in later.
- Part D: real road positions captured in game, and `form` entries in `roads.json`.
- Parts E, F, G: Phase 2 (war menu, escorts, Liberate objective).

Rule: never edit vanilla records in `DPLC.esp`. Everything in this guide is a new
record or only *refers* to a game record.

If the screen does not match what is written, send a screenshot.

Status (2026-11-12): A, B, B6, C, E-O done (QUEST_VERSION 7). D later.

---

## Before you start

1. Vortex must have the latest `DPLC-0.1.0` installed (with `Scripts\DPLC\*.pex`
   and `Scripts\Source\User\DPLC\*.psc`).
2. Never compile scripts in the CK (the Compile button, or "Edit Source" then save):
   the CK cannot find the F4SE scripts. Claude compiles them with
   `xmake dplc-papyrus`.
3. Close the game before Claude installs a new build (the running game locks
   `DPLC.dll` and Vortex stops half way).

## A0. Open the CK with Fallout4.esm

1. Steam → Library → **Fallout 4: Creation Kit** → **Play**
2. If it asks to extract scripts, **Yes** is fine; it does not affect the mod.
3. Menu **File → Data...**
4. Double-click **Fallout4.esm** so it has a ✓
   - Tick nothing else and do not press "Set as Active File".
5. **OK**, wait 1-5 minutes for loading.
6. If a Warnings window pops up, press **Yes to All**.

## A1. (no longer needed)

This step used to create a holding cell and the SOS marker. The
`DPLC:Controller` script now places the marker itself at the first SOS (from the
game's `XMarkerHeading`, next to `SanctuaryWorkshopREF`), so no cell is needed.

**Do not touch game cells** in the Cell View or the Cell window (World → Cells).
If one opens by accident, close it with Cancel or X.

## A2. Quest `DPLC_Controller`

### A2.1 Create the quest

1. Object Window → tree on the left **Character → Quest**
2. Right-click the list on the right → **New**
3. Tab **Quest Data**:
   - **ID:** `DPLC_Controller`
   - **Quest Name:** `DPLC Convoy SOS` (placeholder, shown in the Pip-Boy during an
     SOS; the writer can change it later)
   - **Type:** `Misc` (or Miscellaneous)
   - **Priority:** `50`
   - Tick **Start Game Enabled**
   - Do **not** tick **Run Once**
4. If the CK asks whether to create a new quest, **Yes**.

### A2.2 Alias `SOSTarget`

1. Tab **Quest Aliases** → right-click the empty list → **New Reference Alias**
2. Set:
   - **Alias Name:** `SOSTarget`
   - Tick **Optional**
   - Tick **Allow Disabled**
   - **Fill Type:** **Specific Reference**, left empty (NONE)
   - **OK**

### A2.3 Objective 10

1. Tab **Quest Objectives** → right-click the objective list → **New**
2. Set:
   - **Objective Index:** `10`
   - **Display Text:** `Answer the convoy's distress call`
3. In **Target** below, right-click → **New** → **Target Alias:** `SOSTarget`
4. **OK** to close the quest window and save the quest before adding the script.

### A2.4 Script and properties

1. Double-click `DPLC_Controller` again → tab **Scripts**
2. **Add** → type `DPLC:Controller` in the search box → select it → **OK**
3. Select `DPLC:Controller` in the list → **Properties**
4. **Auto-Fill All** fills these by itself:
   `XMarkerHeading`, `LvlRaider`, `LvlGunner`, `ActorTypeHuman`, `ActorTypeSuperMutant`
5. Fill the rest by hand: click the property name, pick the value on the right:

   | Property | Value |
   |---|---|
   | `SOSAlias` | Quest `DPLC_Controller`, Alias `SOSTarget` |
   | `LvlSuperMutant` | `LvlSupermutantMixed` |
   | `LvlBrahmin` | `EncBrahminPack` |
   | `LvlConvoyGuard` | `LvlMinuteman` |
   | `RedFlareExplosion` | `FlareGunExplosionNEW` (optional) |
   | `GreenFlareExplosion` | empty (the green flare is VFX work for a person) |
   | `RadioSOSSound` | empty |

   Properties that already have a default (`AttackersMin`, `TickSeconds`, ...) stay
   as they are.
6. **OK** (close Properties) → **OK** (close the quest)

## A3. Save

1. **File → Save**
2. Name it `DPLC.esp` → **Save**. It goes to `Fallout 4\Data\DPLC.esp`.
3. Close the CK.
4. Tell Claude, who checks that the esp has only new records.

## A4. Enable the esp and test

1. Vortex → tab **Plugins** → find `DPLC.esp` → **Enable**
   - The CK wrote this file straight into Data, so Vortex does not manage it. That
     is fine during development.
2. Start the game through F4SE and load a test save (e.g. Save70).
3. Console → `sqv DPLC_Controller`: the quest is **running** and the
   `DPLC:Controller` properties have the values above.
4. `cgf "DPLC:Debug.SendTestConvoy" "sanctuary" "castle"`
5. Press `T`, wait 6-12 hours. **No need to type Tick**: a few seconds after waiting,
   convoy messages appear top left by themselves.
6. If an SOS happens there is an SOS message box and the objective
   **"Answer the convoy's distress call"** with a map marker.

Known limit: road positions in `roads.json` are placeholders with z = 0, so the
SOS marker can be in the wrong place or underground. This part only tests that a
marker appears; the 3D fight is tested after the real positions of part D.

---

# Part B: convoy crate (buildable in a workshop)

Result: the player can build a "Convoy Crate" in any settlement's workshop
(Furniture → Containers). Using it opens a menu: dispatch convoy, change
destination, open crate, cancel. The crate finds its own settlement; nothing is set
per crate.

Everything here is a new record or a copy of a game record made with **Duplicate**
(a new record; the original is not changed).

## B0. Open the CK with DPLC.esp

1. **File → Data...**
2. Double-click **Fallout4.esm** so it has a ✓
3. Double-click **DPLC.esp** so it has a ✓, then **Set as Active File**
   (needed so new things are saved into DPLC.esp)
4. **OK** and wait for loading.

## B1. 4-button menu (Message)

1. Object Window → **Miscellaneous → Message** → right-click the list → **New**
2. Set:
   - **ID:** `DPLC_ConvoyCrateMenu` (exactly this, so Auto-Fill finds it)
   - **Message Text:** `C.H.A.S.E. supply crate.` (placeholder)
   - Tick **Message Box** (otherwise it shows in the corner instead of a box with buttons)
3. **Menu Buttons**: right-click → **New**, one button at a time, **in this order**
   (the script uses button numbers 0-3):
   1. `Dispatch convoy`
   2. `Change destination`
   3. `Open crate`
   4. `Cancel`
4. **OK**

## B2. The crate (Container)

1. Object Window → **WorldObjects → Container**
2. **Filter**: type `FootLocker01`
3. Right-click **FootLocker01** → **Duplicate**.
   A new row appears, named like `FootLocker01DUPLICATE001`.
4. Double-click **the new copied row** (never open the original).
5. Set:
   - **ID:** `DPLC_ConvoyCrate`
   - **Name:** `Convoy Crate` (placeholder)
   - If the Inventory list has items, right-click and remove them.
6. **Scripts** (same window) → **Add** → type `DPLC` → select **DPLC:ConvoyCrate** → **OK**
7. Select `DPLC:ConvoyCrate` → **Properties** → **Auto-Fill All**.
   `DPLC_ConvoyCrateMenu` must no longer be red. Leave the others.
8. **OK** (Properties) → **OK** (Container)
   - If the CK asks whether to create a new object because the ID changed, answer
     **No** (it only renames the copy).

## B3. Workshop recipe (Constructible Object)

1. Object Window → **Items → Constructible Object**
2. **Filter**: type `workshop_co_FootLocker01`
3. Right-click **workshop_co_FootLocker01** → **Duplicate**
4. Double-click **the new copied row**
5. Set:
   - **ID:** `DPLC_co_ConvoyCrate`
   - **Created Object:** `DPLC_ConvoyCrate` (use Filter or type in the dropdown)
   - Keep the rest as copied: Workbench Keyword, Category
     `WorkshopRecipeFilterFurniture02Containers`, components Steel 2 / Wood 4
6. **OK** (if asked about a new object, **No** as before)

## B4. Save

1. **File → Save** (goes into DPLC.esp, the Active File)
2. Close the CK and tell Claude, who checks the esp.

## B5. Test in game

1. Go to Sanctuary, workshop mode → **Furniture → Containers** → **Convoy Crate**
2. Place it, leave workshop mode.
3. Use the crate → the menu opens.
4. **Open crate** → put items in (ammo, aid).
5. Use the crate again → **Change destination** until "Destination: Red Rocket Truck Stop".
6. **Dispatch convoy** → "Convoy #… departs for Red Rocket Truck Stop."
7. Walk around or wait (time runs by itself). When it says delivered, the items are
   in Red Rocket's workbench.

## B6. Dynamic destination menu

The main menu names the current destination; the list comes from `roads.json` at
run time, so adding or removing settlements never needs a CK change.

Message buttons never get `<Alias=...>` text in game, so in the end "Change
destination" steps to the next settlement and the main menu text names it. The
list menu, the AV and DestSlot1..9 below are unused but **must not be deleted**:
deleting aliases shifts the IDs of the later ones and the scripts lose them.

**The order in which aliases are created matters** (scripts use their IDs).

Open the CK as in B0 (Fallout4.esm + DPLC.esp as Active File).

### B6.1 Counter (Actor Value)

This CK cannot pick a Global in a button condition, so an Actor Value on the player
is used instead.

1. Object Window → **Miscellaneous → Actor Value** → right-click → **New**
2. **ID:** `DPLC_DestinationSlots` (exactly this, for Auto-Fill), the rest default → **OK**

(An old Global `DPLC_DestinationCount`, if any, is unused: right-click → Delete.)

### B6.2 Ten name slots in the quest

1. Double-click quest **DPLC_Controller** → tab **Quest Aliases**
2. Right-click the table → **New Location Alias**, 10 times **in this order**:
   `DestSlot1`, `DestSlot2`, `DestSlot3`, `DestSlot4`, `DestSlot5`, `DestSlot6`,
   `DestSlot7`, `DestSlot8`, `DestSlot9`, `DestChosen`
3. For each: type the **Alias Name**, tick **Optional**, leave the fill empty, like
   SOSTarget → **OK**
4. The table has 11 rows: SOSTarget, then the 10 slots in the order above → **OK**

### B6.3 Main menu shows the destination

1. Open Message **DPLC_ConvoyCrateMenu**
2. **Owner Quest:** `DPLC_Controller`
3. **Message Text**, 2 lines (Enter for a new line):
   ```
   C.H.A.S.E. supply crate.
   Destination: <Alias=DestChosen>
   ```
4. Leave the buttons → **OK**

### B6.4 Destination list menu (unused, keep it)

1. Object Window → **Miscellaneous → Message** → right-click → **New**
2. **ID:** `DPLC_ConvoyDestinationMenu`, tick **Message Box**,
   **Owner Quest:** `DPLC_Controller`, **Message Text:** `Choose a destination.`
3. **Menu Buttons**, 10 **in order** (Item Text):
   `<Alias=DestSlot1>` ... `<Alias=DestSlot9>`, then `Back`
4. **Condition hiding empty slots**, on the first 9 buttons (not Back):
   select the button → under **Item Conditions** press **New** →
   - **Condition Function:** `GetValue` (pick the function with the button above the
     dropdown, then Tab, before the parameter, or the parameter picker stays on ObjectID)
   - **Parameters** (the INVALID button): Actor Value `DPLC_DestinationSlots`
   - **Run on:** `Subject` (the player)
   - **Comparison:** `>`
   - **Value:** the button's index (Index 0 → `0`, Index 1 → `1`, ..., Index 8 → `8`)
   - **OK**
5. **OK**

### B6.5 Link to the crate

1. WorldObjects → Container → **DPLC_ConvoyCrate** → Scripts →
   `DPLC:ConvoyCrate` → **Properties** → **Auto-Fill All**.
   Nothing may be red (`DPLC_ConvoyDestinationMenu`, `DPLC_DestinationSlots`,
   `DPLC_Controller` filled) → **OK** → **OK**
   (If a property `DPLC_DestinationCount` still shows, the CK remembers the old
   script: Save, close the CK, reopen and do this step again.)
2. **File → Save**, close the CK.

CK prompts: "Rename Confirmation" → **Yes**; "Create New Object?" → **No**.

## E. War, round 1 (Phase 2, docs/PHASE2_DESIGN.md)

Menu when the enemy attacks a sector or a settlement: **Defend** (the garrison
fights) or **Withdraw**. Without it the mod still works: it only reports, and the
garrison fights.

⚠️ **Never do A0-A4 again** (first time only; doing them again makes a new empty
quest). Open the CK as in **B0** only: File → Data → ✓ Fallout4.esm, ✓ DPLC.esp →
select DPLC.esp → **Set as Active File** → OK, then go straight to E1.

### E1. Sector name slot in the quest
1. Double-click quest **DPLC_Controller** → tab **Quest Aliases**
2. Right-click the table → **New Location Alias**
3. **Alias Name:** `WarSector`, tick **Optional**, fill left empty → **OK**
4. The table has 12 rows, the last is `WarSector` → **OK**

### E2. Attack menu (Message)
1. Object Window → **Miscellaneous → Message** → right-click → **New**
2. **ID:** `DPLC_ZoneAttackMenu`, tick **Message Box**, **Owner Quest:** `DPLC_Controller`
3. **Message Text** (3 lines, Enter for a new line):
   ```
   C.H.A.S.E. war alert.
   Counterattack on <Alias=WarSector>.
   Hold chance %.0f percent. Fight in %.1f hours.
   ```
4. **Menu Buttons**, 2 **in order**: `Defend`, then `Withdraw` (no conditions)
5. **OK**

### E3. Link to the script
1. Quest **DPLC_Controller** → tab **Scripts** → `DPLC:Controller` → **Properties**
2. Select `DPLC_ZoneAttackMenu` → **Edit Value** → pick `DPLC_ZoneAttackMenu` → **OK** → **OK**
3. **File → Save**, close the CK and tell Claude (QUEST_VERSION becomes 3 so the
   quest picks up the new slot).

## F. Convoy escorts, round 2 (Phase 2)

⚠️ Open the CK as in **B0** only (never A0-A4), then:

### F1. Escort gear locker (Container)
1. Object Window → **WorldObjects → Container** → Filter: `FootLocker01`
2. Right-click **FootLocker01** → **Duplicate**
3. Double-click **the new copied row** (never open the original)
4. **ID:** `DPLC_EscortLocker`, **Name:** `Escort gear`
   - If the Inventory has items, right-click and remove them
   - **Scripts: leave empty**
5. **OK** (if asked to create a new object, **No**)

### F2. Escort menu (Message)
1. **Miscellaneous → Message** → right-click → **New**
2. **ID:** `DPLC_ConvoyEscortMenu`, tick **Message Box**, **Owner Quest:** `DPLC_Controller`
   (Title empty)
3. **Message Text** (5 lines):
   ```
   Minutemen: %.0f (%.0f available)
   Synths: %.0f (%.0f available)
   Settlers: %.0f. Next settler: level %.0f, gear %.0f
   Escort power: %.0f
   Morale: %.0f
   ```
4. **Menu Buttons**, 8 in order: `Add Minuteman`, `Remove Minuteman`, `Add synth`,
   `Remove synth`, `Next settler`, `Take this settler`, `Clear settlers`, `Back`
5. **OK**

### F3. Change the crate menu `DPLC_ConvoyCrateMenu`
1. Double-click **DPLC_ConvoyCrateMenu**
2. **Message Text**, add a 3rd line:
   ```
   C.H.A.S.E. supply crate.
   Destination: <Alias=DestChosen>
   Escort power: %.0f. Morale: %.0f
   ```
3. **Menu Buttons** must be 6, in this order (edit the old buttons' Item Text and add
   2 new ones):
   `Dispatch convoy`, `Change destination`, `Escort`, `Escort gear`, `Open crate`, `Cancel`
4. **OK**

### F4. Link to the crate
1. **WorldObjects → Container → DPLC_ConvoyCrate** → Scripts → `DPLC:ConvoyCrate` →
   **Properties** → **Auto-Fill All**
   (`DPLC_ConvoyEscortMenu` and `DPLC_EscortLocker` must have values)
2. **OK** → **OK** → **File → Save** → close the CK and tell Claude.

## G. Liberate objective for occupied settlements (Phase 2)

Occupied settlements become a quest objective in the Pip-Boy, with markers on the
map and compass. (Renaming the map marker to `<Name> - OCCUPIED` is done in the DLL,
no CK needed.)

⚠️ Open the CK as in **B0** only (never A0-A4)

### G1. List of occupied settlements (Ref Collection Alias)
1. Double-click quest **DPLC_Controller** → tab **Quest Aliases**
2. Right-click the table → **New Ref Collection Alias**
3. **Alias Name:** `OccupiedWorkshops`
4. Tick **Optional**, leave the Fill Type empty → **OK** (Allow Reserved is greyed out for
   script-filled aliases; not needed)
5. The table has 13 rows, the last is `OccupiedWorkshops` (ID 12) → send a screenshot
   of the table

### G2. Quest objective 20
1. Tab **Quest Objectives** → right-click → **New**
2. **Objective Index:** `20`
3. **Display Text:** `Liberate occupied settlements` (placeholder; the writer can change it)
4. **Quest Targets**: right-click → **New** → **Target Alias:** `OccupiedWorkshops`
5. **OK** → **OK**

### G3. "Defend <settlement>" objective
Shown when the player answers **Defend** to an attack on a settlement, with a
marker on its workbench; done when the attack is beaten off, **failed** when the
settlement falls. Arriving before the deadline starts the fight in 3D.

**Create the two aliases in this order** (scripts use their IDs 13 and 14):
1. Tab **Quest Aliases** → right-click → **New Reference Alias**
   - **Alias Name:** `DefendTarget`
   - Tick **Optional** and **Allow Disabled** (Allow Reserved is greyed out; not needed)
   - **Fill Type:** **Specific Reference**, left empty (NONE) → **OK**
2. Right-click → **New Location Alias**
   - **Alias Name:** `DefendLocation`, tick **Optional**, fill left empty → **OK**
3. The table has 15 rows: ..., `OccupiedWorkshops` (12), `DefendTarget` (13),
   `DefendLocation` (14) → send a screenshot of the table
4. Tab **Quest Objectives** → right-click → **New**
   - **Objective Index:** `30`
   - **Display Text:** `Defend <Alias=DefendLocation>` (placeholder; the writer can change
     the words, but keep `<Alias=DefendLocation>`)
   - **Quest Targets**: right-click → **New** → **Target Alias:** `DefendTarget`
5. **OK** → **OK**
6. **File → Save**, close the CK and tell Claude (QUEST_VERSION becomes 4 so the
   quest picks up the new slots).

## C. The C.H.A.S.E. holotape (orders, battles, reports)

The holotape plays in the Pip-Boy (no terminal in the world: owner's decision
2026-10-31). Choosing a target puts a quest marker on it, so you see it on the
Pip-Boy map; "Next target" moves the marker. All texts here are plain system text
(placeholders); the writer's pages go in later.

Each action item has a one-line **Papyrus Fragment** that calls
`DPLC:HoloMenu.Run(<page>, <item number>)`. (A script in the terminal's Papyrus
Scripts box does not work: that box takes only ObjectReference scripts.) The page
and item numbers must match the lists below; items are numbered in the order they
are added (the ID column), so **add the items in exactly the order below**.
The CK compiles the fragments itself (`DPLC:HoloMenu` uses only vanilla scripts) and
writes `Fragments\Terminals\TERM_DPLC_*` into the game's Scripts folder; Claude copies
them into the repo for packaging.

⚠️ Open the CK as in **B0** only (never A0-A4). Do C1-C3, save, then C4-C7.

### C1. Two slots in the quest
1. Double-click quest **DPLC_Controller** → tab **Quest Aliases**
2. Right-click → **New Reference Alias**
   - **Alias Name:** `OrderTarget`
   - Tick **Optional** and **Allow Disabled**
   - **Fill Type:** **Specific Reference**, left empty (NONE) → **OK**
3. Right-click → **New Location Alias**
   - **Alias Name:** `OrderLocation`, tick **Optional**, fill left empty → **OK**
4. The table has 17 rows: ..., `DefendLocation` (14), `OrderTarget` (15),
   `OrderLocation` (16) → send a screenshot of the table

### C2. Objective 40 (the target marker)
1. Tab **Quest Objectives** → right-click → **New**
2. **Objective Index:** `40`
3. **Display Text:** `C.H.A.S.E. target: <Alias=OrderLocation>`
4. **Quest Targets**: right-click → **New** → **Target Alias:** `OrderTarget`
5. **OK** → **OK**

### C3. Confirm menu (Message)
1. **Miscellaneous → Message** → right-click → **New**
2. **ID:** `DPLC_OrderConfirmMenu`, tick **Message Box**, **Owner Quest:** `DPLC_Controller`
3. **Message Text** (4 lines):
   ```
   C.H.A.S.E. order.
   Target: <Alias=OrderLocation>
   Troops: %.0f Minutemen. Win chance about %.0f percent.
   Send it?
   ```
4. **Menu Buttons**, 2 in order: `Send`, then `Cancel`
5. **OK**, then **File → Save** (keep the CK open)

### C4. The menus (Terminal records)
Object Window → **WorldObjects → Terminal** → right-click → **New**. Make the
three sub-menus first, then the main menu (it links to them).

For **every** terminal below:
- **ID**, **Name** and **Header Text** `C.H.A.S.E.`; Welcome Text empty.
- **Body Text**: right-click the Body Text list → **New** → the line as written.
- Each menu item: right-click the **Menu Items** list → **New** → **Item Text**,
  Response Text empty. An action: **Submenu** NONE and, on the right, ◉ **Force
  Redraw** (the list shows `[Refresh current list]`). A link to another menu:
  ◉ **Submenu** and pick that terminal (no fragment).
- Action items only: select the item, type in the **Papyrus Fragment** box
  `DPLC:HoloMenu.Run(<page>, <item number>)`, e.g. `DPLC:HoloMenu.Run(3, 1)` for
  the first Reports item, then **Compile**.
- Leave the **Papyrus Scripts** box (top) empty. A new terminal must be closed
  with **OK** once before some buttons work; if OK is below the screen, click the
  ID box and press **Enter**.

**C4.1 `DPLC_HolotapeReports`** (Name `C.H.A.S.E. Reports`) — Body Text:
`C.H.A.S.E. reports.` — **page 3**. Items in this order, all Force Redraw:
`Sectors`, `Battles`, `Threat assessment`, `Convoys`, `Checkpoints`, `Logistics summary`

**C4.2 `DPLC_HolotapeOrders`** (Name `C.H.A.S.E. Orders`) — Body Text:
`Orders. Pick the kind, then target, plan and troops. Send.` — **page 1**.
Items in this order, all Force Redraw:
`Assault an enemy sector`, `Raid an enemy sector`, `Liberate a settlement`,
`Next target`, `Next plan`, `Troops: 5`, `Troops: 10`, `Troops: 20`,
`Troops: half the pool`, `Troops: all`, `Send order`, `Clear target marker`

**C4.3 `DPLC_HolotapeBattles`** (Name `C.H.A.S.E. Battles`) — Body Text:
`Battles under way.` — **page 2**. Items in this order, all Force Redraw:
`Next battle`, `Next plan`, `Send the new plan`, `Retreat`,
`Field commander: none`, `Field commander: Preston Garvey`,
`Field commander: Ronnie Shaw`

**C4.4 `DPLC_HolotapeMain`** (Name `C.H.A.S.E.`) — Body Text:
`C.H.A.S.E. command holotape.` — **page 0**. Items in this order:

| # | Item Text | Type |
|---|---|---|
| 1 | `Orders` | ◉ Submenu → `DPLC_HolotapeOrders` |
| 2 | `Battles under way` | ◉ Submenu → `DPLC_HolotapeBattles` |
| 3 | `Reports` | ◉ Submenu → `DPLC_HolotapeReports` |
| 4 | `Establish checkpoint here` | Force Redraw, fragment `DPLC:HoloMenu.Run(0, 4)` |

### C5. The holotape (Holotape record)
1. Object Window → **Items → Holotape** → right-click → **New**
2. **ID:** `DPLC_ChaseHolotape`, **Name:** `C.H.A.S.E. Holotape` (placeholder: the
   owner/writer picks the real name; changing it later needs no code)
3. **Type:** **Terminal** → `DPLC_HolotapeMain`
4. Weight 0, Value 0 → **OK**
5. **Model** (else the Pip-Boy shows no picture): open any vanilla holotape, read its
   **Model** path and **Cancel** (never OK a vanilla record); then in
   `DPLC_ChaseHolotape` → Model **Edit** → pick the same file → **OK**

### C6. Link to the quest script
1. Quest **DPLC_Controller** → tab **Scripts** → `DPLC:Controller` → **Properties**
2. **Auto-Fill All** (`DPLC_OrderConfirmMenu` and `DPLC_ChaseHolotape` must have values)
   → **OK** → **OK**

### C7. Save
**File → Save**, close the CK and tell Claude (Claude backs `DPLC.esp` up in
`esp/`; QUEST_VERSION becomes 5 so the quest picks up the new slots; the holotape is
then put in your inventory once).

## H. Checkpoints menu on the holotape

Picks a chokepoint and builds a checkpoint there from anywhere, and switches
automatic checkpoints on or off (docs/PHASE2_DESIGN.md "Automatic checkpoints").
No quest change, so QUEST_VERSION stays 5. Open the CK as in **B0**.

### H1. The menu (Terminal record)
Object Window → **WorldObjects → Terminal** → right-click → **New**, set up like C4:
- **ID** `DPLC_HolotapeCheckpoints`, **Name** `C.H.A.S.E. Checkpoints`, **Header Text**
  `C.H.A.S.E.`; Body Text: `Checkpoints. Pick a site, then build.` — **page 4**.
- Items in this order, all ◉ **Force Redraw**, each with its fragment, then **Compile**:

| # | Item Text | Papyrus Fragment |
|---|---|---|
| 1 | `Next site` | `DPLC:HoloMenu.Run(4, 1)` |
| 2 | `Build checkpoint` | `DPLC:HoloMenu.Run(4, 2)` |
| 3 | `Automatic checkpoints: on/off` | `DPLC:HoloMenu.Run(4, 3)` |

- **OK** once (if OK is off-screen: click the ID box, press **Enter**).

### H2. Link it from the main menu
1. Open **`DPLC_HolotapeMain`** → **Menu Items** → right-click → **New**
2. **Item Text** `Checkpoints`, ◉ **Submenu** → `DPLC_HolotapeCheckpoints` (no fragment)
3. It must be item **5**, below `Establish checkpoint here` → **OK**

### H3. Save
**File → Save**, close the CK and tell Claude (Claude backs up `DPLC.esp` and the new
fragment script).

## I. Enemy posts, feints and blowing up our posts (holotape items)

Four new menu items on two existing terminals (docs/PHASE2_DESIGN.md "Enemy
checkpoints"). No quest change: QUEST_VERSION stays 5. Open the CK as in **B0**.
Until this is done, the console runs the same: `cgf "DPLC:HoloMenu.Run" 1 13`.

### I1. Orders menu `DPLC_HolotapeOrders`
Open it → **Menu Items** → right-click → **New**, twice, at the **end** of the list
(after `Clear target marker`), each ◉ **Force Redraw** with its fragment, **Compile**:

| # | Item Text | Papyrus Fragment |
|---|---|---|
| 13 | `Take an enemy post` | `DPLC:HoloMenu.Run(1, 13)` |
| 14 | `Feint at an enemy sector` | `DPLC:HoloMenu.Run(1, 14)` |

### I2. Checkpoints menu `DPLC_HolotapeCheckpoints`
Same, at the end (after `Automatic checkpoints: on/off`):

| # | Item Text | Papyrus Fragment |
|---|---|---|
| 4 | `Next post of ours` | `DPLC:HoloMenu.Run(4, 4)` |
| 5 | `Blow up that post` | `DPLC:HoloMenu.Run(4, 5)` |

### I3. Save
**OK** on both terminals, **File → Save**, close the CK and tell Claude.

## J. One-page Order and Battle menus, and the Garrison box

Testers found the holotape confusing (owner, 2026-11-11). Two new menus replace
the old Orders and Battles menus: every button shows the whole page again, with
back and forward buttons, the field commander on the page and troops by 5. A
message box sets the garrison of any place by number. The old menus stay in the
esp (unused), so nothing breaks while you work. Open the CK as in **B0**.
Until this is done, the console runs the same: `cgf "DPLC:HoloMenu.Run" 5 7`
(page 5, item 7 = next target), `cgf "DPLC:HoloMenu.Run" 0 6` (garrisons).

### J1. Garrison box (Message)
1. **Miscellaneous → Message** → right-click → **New**
2. **ID:** `DPLC_GarrisonMenu`, tick **Message Box**, **Owner Quest:** `DPLC_Controller`
3. **Message Text** (2 lines):
   ```
   Garrison: <Alias=OrderLocation>
   Stationed: %.0f   Reserve: %.0f
   ```
4. **Menu Buttons**, exactly 8 (index 0-7), one row each:

   | Index | Button Text |
   |---|---|
   | 0 | `-10` |
   | 1 | `-1` |
   | 2 | `+1` |
   | 3 | `+10` |
   | 4 | `All of the reserve` |
   | 5 | `None` |
   | 6 | `Next place` (one button, two words) |
   | 7 | `Done` |
5. **OK**

### J2. Order menu (Terminal record) — page 5
Object Window → **WorldObjects → Terminal** → right-click → **New**, set up like C4
(ID, Name and Header Text, Body Text, items ◉ **Force Redraw**, a fragment each,
**Compile**, **OK** once):
- **ID** `DPLC_HolotapeOrderPage`, **Name** `C.H.A.S.E. Order`, **Header Text** `C.H.A.S.E.`
- **Body Text:** `Orders. Every button shows the whole order.`
- Items in exactly this order:

| # | Item Text | Papyrus Fragment |
|---|---|---|
| 1 | `Assault an enemy sector` | `DPLC:HoloMenu.Run(5, 1)` |
| 2 | `Raid an enemy sector` | `DPLC:HoloMenu.Run(5, 2)` |
| 3 | `Liberate a settlement` | `DPLC:HoloMenu.Run(5, 3)` |
| 4 | `Take an enemy post` | `DPLC:HoloMenu.Run(5, 4)` |
| 5 | `Feint at an enemy sector` | `DPLC:HoloMenu.Run(5, 5)` |
| 6 | `< Previous target` | `DPLC:HoloMenu.Run(5, 6)` |
| 7 | `Next target >` | `DPLC:HoloMenu.Run(5, 7)` |
| 8 | `< Previous plan` | `DPLC:HoloMenu.Run(5, 8)` |
| 9 | `Next plan >` | `DPLC:HoloMenu.Run(5, 9)` |
| 10 | `Change field commander` | `DPLC:HoloMenu.Run(5, 10)` |
| 11 | `Troops -5` | `DPLC:HoloMenu.Run(5, 11)` |
| 12 | `Troops +5` | `DPLC:HoloMenu.Run(5, 12)` |
| 13 | `Troops: all of the reserve` | `DPLC:HoloMenu.Run(5, 13)` |
| 14 | `SEND THE ORDER` | `DPLC:HoloMenu.Run(5, 14)` |
| 15 | `Show the order` | `DPLC:HoloMenu.Run(5, 15)` |
| 16 | `Clear target marker` | `DPLC:HoloMenu.Run(5, 16)` |

### J3. Battle menu (Terminal record) — page 6
Same way:
- **ID** `DPLC_HolotapeBattlePage`, **Name** `C.H.A.S.E. Battle`, **Header Text** `C.H.A.S.E.`
- **Body Text:** `Battles under way. Every button shows the whole battle.`
- Items in exactly this order:

| # | Item Text | Papyrus Fragment |
|---|---|---|
| 1 | `< Previous battle` | `DPLC:HoloMenu.Run(6, 1)` |
| 2 | `Next battle >` | `DPLC:HoloMenu.Run(6, 2)` |
| 3 | `< Previous plan` | `DPLC:HoloMenu.Run(6, 3)` |
| 4 | `Next plan >` | `DPLC:HoloMenu.Run(6, 4)` |
| 5 | `Send the new plan` | `DPLC:HoloMenu.Run(6, 5)` |
| 6 | `Reinforce +5` | `DPLC:HoloMenu.Run(6, 6)` |
| 7 | `Change field commander` | `DPLC:HoloMenu.Run(6, 7)` |
| 8 | `Retreat` | `DPLC:HoloMenu.Run(6, 8)` |
| 9 | `Show the battle` | `DPLC:HoloMenu.Run(6, 9)` |

### J4. Main menu `DPLC_HolotapeMain`
1. Open it → **Menu Items**
2. Item 1 `Orders`: keep the text, change ◉ **Submenu** to `DPLC_HolotapeOrderPage`
3. Item 2 `Battles under way`: change ◉ **Submenu** to `DPLC_HolotapeBattlePage`
4. Right-click → **New** at the **end** of the list: **Item Text** `Garrisons`,
   ◉ **Force Redraw**, fragment `DPLC:HoloMenu.Run(0, 6)`, **Compile**. It must be
   item **6**, below `Checkpoints`.
5. **OK**

### J5. Link to the quest script
1. Quest **DPLC_Controller** → tab **Scripts** → `DPLC:Controller` → **Properties**
2. **Auto-Fill All** (`DPLC_GarrisonMenu` must have a value) → **OK** → **OK**

### J6. Save
**File → Save**, close the CK and tell Claude (Claude backs up `DPLC.esp` and the new
fragment scripts, and raises QUEST_VERSION to 6 so a running game picks up the
new property).

## K. Command menu: spies, front commander, morning report

One new menu (owner's decisions 2026-11-11). You can do it together with J (same
CK session). No quest change. Until it is done the console runs the same:
`cgf "DPLC:HoloMenu.Run" 7 1` (morning report) ... `7 8` (send the agent),
`7 9` (quartermaster on/off).

### K1. Command menu (Terminal record) — page 7
Like J2:
- **ID** `DPLC_HolotapeCommand`, **Name** `C.H.A.S.E. Command`, **Header Text** `C.H.A.S.E.`
- **Body Text:** `Command. Reports, the front commander and our agents.`
- Items in exactly this order:

| # | Item Text | Papyrus Fragment |
|---|---|---|
| 1 | `Morning report` | `DPLC:HoloMenu.Run(7, 1)` |
| 2 | `Named soldiers` | `DPLC:HoloMenu.Run(7, 2)` |
| 3 | `Army and arsenal` | `DPLC:HoloMenu.Run(7, 3)` |
| 4 | `Front commander: change orders` | `DPLC:HoloMenu.Run(7, 4)` |
| 5 | `Automatic garrisons: on/off` | `DPLC:HoloMenu.Run(7, 5)` |
| 6 | `Spy mission: next kind` | `DPLC:HoloMenu.Run(7, 6)` |
| 7 | `Spy target: next` | `DPLC:HoloMenu.Run(7, 7)` |
| 8 | `Send the agent` | `DPLC:HoloMenu.Run(7, 8)` |
| 9 | `Quartermaster: on/off` | `DPLC:HoloMenu.Run(7, 9)` |

Item 9 was added 2026-11-11 (quartermaster). If you already made this menu with 8
items, just add item 9 at the end.

### K2. Link it from the main menu
1. Open **`DPLC_HolotapeMain`** → **Menu Items** → right-click → **New** at the end
2. **Item Text** `Command`, ◉ **Submenu** → `DPLC_HolotapeCommand` (no fragment). It must
   be item **7**, below `Garrisons`. → **OK**

### K3. Save
**File → Save**, close the CK and tell Claude.

## L. Map markers on our armies

Owner's request 2026-11-11: while an army marches, the Pip-Boy map and the compass
show where it is, with its own marker ("Our army on the march"), apart from the
target marker. Up to 3 armies at once. You can do it in the same CK session as J
and K. It changes the quest, so after saving Claude raises QUEST_VERSION.

### L1. Three slots in the quest
1. Double-click quest **DPLC_Controller** → tab **Quest Aliases**
2. Right-click → **New Reference Alias**, 3 times **in this order**:
   `ArmyMarker1`, `ArmyMarker2`, `ArmyMarker3`
   - Tick **Optional** and **Allow Disabled**
   - **Fill Type:** **Specific Reference**, left empty (NONE) → **OK**
3. The table now has 20 rows: ..., `OrderLocation` (16), `ArmyMarker1` (17),
   `ArmyMarker2` (18), `ArmyMarker3` (19) → send a screenshot of the table

### L2. Objective 50
1. Tab **Quest Objectives** → right-click → **New**
2. **Objective Index:** `50`
3. **Display Text:** `Our army on the march` (placeholder; the writer can change it)
4. **Quest Targets**: right-click → **New** → **Target Alias:** `ArmyMarker1`; again
   **New** → `ArmyMarker2`; again **New** → `ArmyMarker3`
5. **OK** → **OK**

### L3. Save
**File → Save**, close the CK and tell Claude.

## M. Settlers hold their barricade (AI package)

Owner's decision 2026-11-11: in an uprising the settlers stay behind their barricade
and shoot from it until they see we are winning, then charge out. Today the script
only walks them back now and then; this package holds them there, also in combat.
Open the CK as in **B0**. It changes the quest (Claude raises QUEST_VERSION after).
Nothing here has been tried yet: send a screenshot after each step.

### M1. Two slots in the quest (in this order)
1. Quest **DPLC_Controller** → tab **Quest Aliases** → right-click → **New Reference Alias**
   - **Alias Name:** `BarricadeSpot`
   - Tick **Optional** and **Allow Disabled**
   - ◉ **Specific Reference**, left empty → **OK**
2. Right-click → **New Ref Collection Alias**
   - **Alias Name:** `Barricaders`, tick **Optional**, fill left empty → **OK**
3. The table now has 22 rows: ..., `ArmyMarker3` (19), `BarricadeSpot` (20),
   `Barricaders` (21) → screenshot

### M2. The package
1. Object Window → **Character → Package** → right-click → **New**
2. **ID:** `DPLC_HoldBarricade`
3. **Package Template:** `HoldPosition` (if the list has no `HoldPosition`, pick
   `Guard` and send a screenshot before going on)
4. Tab **Public Package Data** (or the template's data list): set **Location** (or
   **Hold Location** / **Guard Area**) to **Near Reference Alias** → quest
   `DPLC_Controller`, alias `BarricadeSpot`, **Radius** `300`
5. Tick **Weapon Drawn** if it is there
6. **OK** → screenshot

### M3. A list for combat
1. Object Window → **Miscellaneous → FormList** → right-click → **New**
2. **ID:** `DPLC_HoldBarricadeList`
3. Drag `DPLC_HoldBarricade` from the Object Window into the list → **OK**

### M4. Give the package to the collection
1. Quest **DPLC_Controller** → **Quest Aliases** → double-click `Barricaders`
2. **Alias Package Data** (bottom right): right-click → **Add** → `DPLC_HoldBarricade`
3. Below it, **Combat Override Package List** → `DPLC_HoldBarricadeList` (so they keep
   the spot when the shooting starts)
4. **OK** → **OK**

### M5. Save
**File → Save**, close the CK and tell Claude.

## N. Fixes from play (2026-11-11)

1. **Item texts starting with `<` show as `[` in game** (the holotape reads `<` as
   the start of a tag). Rename, keeping the order and fragments:
   - `DPLC_HolotapeOrderPage` item 6 → `Previous target`, item 8 → `Previous plan`
   - `DPLC_HolotapeBattlePage` item 1 → `Previous battle`, item 3 → `Previous plan`
   - (optional, to match) the `Next ... >` items → `Next target`, `Next plan`,
     `Next battle`
2. **Army markers: straight-line pathing** (a crash came as an army arrived; the
   game finds a navmesh path to every quest target, and these move):
   quest `DPLC_Controller` → **Quest Objectives** → `50` → click each of
   `ArmyMarker1`, `ArmyMarker2`, `ArmyMarker3` in **Target Ref** → tick
   **Use Straight Line Pathing** → **OK**
3. **File → Save**, close the CK and tell Claude (no QUEST_VERSION change needed).

## O. Checkpoint size (2026-11-12)

Owner's decision 2026-11-12: choose the size of a checkpoint yourself (C.H.A.S.E. shows
the advised size and warns when it is too small). One new item; no quest change, no
QUEST_VERSION change. Until it is done: `cgf "DPLC:HoloMenu.Run" 4 6`.

1. Object Window → **WorldObjects → Terminal** → Filter `DPLC` → double-click
   **`DPLC_HolotapeCheckpoints`**
2. **Menu Items** → right-click → **New** at the **end** (it must be item **6**):
   - **Item Text** `Size: next` (no `<` or `>` in item texts)
   - ◉ **Force Redraw**
   - **Papyrus Fragment** `DPLC:HoloMenu.Run(4, 6)` → **Compile**
3. **OK**, **File → Save**, close the CK and tell Claude.

"Establish checkpoint here" (main menu item 4) now works anywhere on a road: it marks
the spot as the site; then open Checkpoints, pick the size and Build.

## P. Build a checkpoint right where you stand (2026-11-12)

Owner's request: "Establish checkpoint here" asks right away (size and confirm), no
more going to the Checkpoints menu. One new message and one property. Afterwards
Claude raises QUEST_VERSION (a new property on the quest script).

### P1. The message
1. Object Window → **Miscellaneous → Message** → right-click → **New**
2. **ID** `DPLC_CheckpointMenu`, tick **Message Box**, **Owner Quest** `DPLC_Controller`
3. **Message Text** (exactly, 5 lines; the game fills each `%.0f` with a number):
   ```
   Build a checkpoint at <Alias=OrderLocation>?
   Size %.0f of %.0f (advised: %.0f)
   1 Small post, 2 Fortified post, 3 Bunker
   Soldiers: %.0f. Danger here: %.0f
   Smaller than advised is likely overrun.
   ```
4. **Menu Buttons**, exactly 4 (index 0-3), one row each:

   | Index | Button Text |
   |---|---|
   | 0 | `Smaller` |
   | 1 | `Bigger` |
   | 2 | `Build` |
   | 3 | `Cancel` |
5. **OK**

### P2. Link it to the quest script
1. Quest **DPLC_Controller** → tab **Scripts** → `DPLC:Controller` → **Properties**
2. **Auto-Fill All** (`DPLC_CheckpointMenu` must get a value) → **OK** → **OK**

### P3. Save
**File → Save**, close the CK and tell Claude.

Until it is done, "Establish checkpoint here" marks the spot and the Checkpoints menu
builds it (Size, then Build).

Later (not now): a quest alias that puts a marker on our disguised agent. His sign is
already a vanilla Minuteman hat (owner and artist 2026-11-11, no CK needed).

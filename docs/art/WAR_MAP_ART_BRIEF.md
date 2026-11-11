# War Map art brief (DPLC, Fallout 4 mod)

Hello! Thank you for helping. This sheet lists every image we need for the **War
Map**. Please make **one PNG per image**; we put them together in the mod
ourselves, so you never need to draw the full screen.

## Game icons first (owner's decision 2026-11-11)

The War Map uses Fallout 4's own art wherever the game already has it: the Pip-Boy
world map as the base, and the game's map-marker and Pip-Boy icons for settlements,
bases and factions. The mod loads them from the game's own files when it runs; it
does not copy or ship them. The code-drawn placeholders were removed.

So **please wait before drawing anything below**. When the War Map is built we will
check which of these images the game really lacks and send you a short list. Only
those are needed, in the style and with the rules on this sheet.

## What the mod is (short)

*Dynamic Faction Patrol & Logistics Commander* turns the player (the Minutemen
General) into a war commander in the Commonwealth. The map is split into
**sectors** held by factions (Gunners, Raiders, Super Mutants, Feral Ghouls,
Mirelurks, The Forged...). The player sends **armies** that march along the
roads, fights **battles**, builds **checkpoints** on roads, defends and frees
**settlements**, and pushes a **frontline** forward.

The **War Map** is the strategic map where the player sees all of this at once:
who holds each sector, where the frontline runs, which armies are marching, where
battles are, and where our checkpoints and settlements are.

## Look and feel

- A **pre-war US Army planning map** that someone has kept using after the war:
  printed paper map, grease pencil and stencil marks, a bit worn. It should feel
  like it belongs in Fallout 4 without copying any Bethesda artwork.
- Readable first: every icon must still be clear when shown small (about
  32-64 pixels on screen).
- Faction colours stay the same on every image (see the table below).

## Technical rules (please read)

- **PNG**, one image per file. **Transparent background** for everything except
  the base map and paper textures.
- Sizes are **powers of two** (128, 256, 512, 1024, 2048) exactly as listed.
- **No text inside the images** (no place names, no labels, no numbers). The mod
  writes names itself; place names can change with other mods.
- **North is up.** Keep the shape of the Commonwealth true to the Pip-Boy map
  (use it only as a reference for geography; please draw it your own way).
- Icons: centred, about 10% empty margin around the edge.
- Name files as in the list (lower case, underscores). Send them one at a time in
  any order; the priority below tells us what we can use first.

## Faction colours

| Faction | Colour idea |
|---|---|
| Minutemen (ours) | blue |
| Gunners | olive / khaki |
| Raiders | rust red |
| Super Mutants | sickly yellow-green |
| Feral Ghouls | grey-green |
| Mirelurks | sea teal |
| Deathclaws | black / dark brown |
| The Forged | orange (fire) |
| Brotherhood of Steel | steel grey + dark red |
| The Institute | white / pale cyan |

Exact shades are your choice; just keep them distinct from each other and readable
on the paper map.

## Images we need

### 1. The map itself (priority 1)

| File | Size | What |
|---|---|---|
| `map_base.png` | 2048 x 2048 | The whole Commonwealth as a paper planning map: coast, rivers (the Charles, the Mystic), main roads and highways, towns as simple blocks, the Glowing Sea area in the south-west. Land kept light and plain (the mod paints territory colours over it); water clearly different. No labels, no borders. Not transparent. |
| `map_frame.png` | 2048 x 2048 | A frame / border for the map (worn edge, corner marks, compass rose in a corner). Transparent centre. |
| `paper_panel.png` | 512 x 1024 | A plain paper or clipboard panel for a side list (legend, orders). Not transparent. |

### 2. Faction emblems (priority 2)

256 x 256 each, transparent. Simple stencil-style badges, one per faction:

`faction_minutemen.png`, `faction_gunners.png`, `faction_raiders.png`,
`faction_supermutants.png`, `faction_ghouls.png`, `faction_mirelurks.png`,
`faction_deathclaws.png`, `faction_forged.png`, `faction_brotherhood.png`,
`faction_institute.png`

### 3. Territory and frontline (priority 3)

The territory works like a grand-strategy map: the Commonwealth is cut into many
small **provinces**, each filled flat with its owner's colour, with a darker
border between owners. When our army pushes in, provinces turn blue one by one;
when we pull back, the enemy colour flows back in. **The mod draws the provinces
itself** (their shapes and colours change during play), so please do **not**
draw province borders or territory colours on `map_base.png`. We only need
textures that make the flat colour look hand-made:

| File | Size | What |
|---|---|---|
| `territory_texture.png` | 512 x 512 | A grease-pencil / printed-ink texture laid over the flat territory colour. Repeats on all four sides without a seam. **White/grey only** (we tint it). |
| `territory_hatch.png` | 512 x 512 | Diagonal hatching that repeats without a seam, laid over a province being fought over. White/grey only. |
| `border_segment.png` | 512 x 32 | The border line between two owners, repeating left to right without a seam (a slightly uneven ink line). White/grey only. |
| `frontline_segment.png` | 512 x 64 | A piece of frontline that repeats left to right without a seam (a hand-drawn military line, e.g. line with small teeth or barbed marks). White/grey only. |
| `arrow_attack.png` | 256 x 256 | A bold attack arrow pointing right (we rotate it). White/grey only. |
| `arrow_retreat.png` | 256 x 256 | A dashed or broken arrow pointing right, for a retreat. White/grey only. |

### 4. Armies, convoys, battles (priority 4)

128 x 128 each, transparent.

| File | What |
|---|---|
| `army_ours.png` | Our army on the march (Minutemen unit marker). |
| `army_enemy.png` | An enemy army on the move (plain, we tint it). White/grey only. |
| `convoy.png` | A supply caravan (Brahmin with packs) on the road. |
| `convoy_sos.png` | The same caravan under attack (with an alarm mark). |
| `battle.png` | A battle in progress (crossed rifles or a burst). |
| `battle_won.png` | A battle won (same style, calm, e.g. a planted flag). |
| `battle_lost.png` | A battle lost (same style, e.g. a broken flag). |

### 5. Settlements and bases (priority 5)

128 x 128 each, transparent.

| File | What |
|---|---|
| `settlement_ours.png` | One of our settlements. |
| `settlement_under_attack.png` | Our settlement under attack. |
| `settlement_occupied.png` | A settlement taken by the enemy. |
| `enemy_base.png` | An enemy lair / base (plain, we tint it). White/grey only. |
| `enemy_hq.png` | A faction's main base (e.g. a star or a bigger fortified mark). White/grey only. |
| `nest.png` | A creature nest or infested area (ghouls, mirelurks). |
| `castle_arsenal.png` | The Castle as our arsenal (fort with a shell). |
| `artillery_battery.png` | An artillery battery. |

### 6. Checkpoints on roads (priority 6)

128 x 128 each, transparent. The three tiers of our checkpoints should look like
the same family growing bigger.

| File | What |
|---|---|
| `checkpoint_small.png` | Small checkpoint (a few sandbags, a sign). |
| `checkpoint_fortified.png` | Fortified checkpoint (sandbags and a guard tower). |
| `checkpoint_bunker.png` | Bunker (concrete strongpoint). |
| `checkpoint_building.png` | A checkpoint under construction (scaffold / tools mark). |
| `checkpoint_quiet.png` | A mothballed checkpoint (standing, nobody manning it, e.g. a closed sign). |
| `checkpoint_enemy.png` | An enemy checkpoint (plain, we tint it). White/grey only. |

### 7. Later (no hurry)

128 x 128 each, transparent: `vertibird.png` (Minutemen vertibird, for later),
`trench.png` (a trench line mark, for a later phase).

## When in doubt

Please ask the mod owner; we would rather wait than have you redo work. Thank
you!

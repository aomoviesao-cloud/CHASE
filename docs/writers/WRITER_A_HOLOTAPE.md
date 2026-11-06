# DPLC writing sheet A: the C.H.A.S.E. holotape

For: writer A (the holotape: Chase's voice). Writer B has the radio messages and
menus in a separate sheet. Write in the box under each item ("WRITE HERE"), keep
the `{words in braces}` exactly as they are (the game fills them in), keep within
the limits. "NOW" is today's placeholder: replace it freely, or write KEEP.

## The mod in one page

**Dynamic Faction Patrol & Logistics Commander (DPLC)** is a war-and-logistics mod
for the Commonwealth. The player sends supply convoys (pack Brahmin, escorts)
between settlements on real roads, builds checkpoints on dangerous crossroads,
and, as General of the Minutemen, orders armies to take enemy ground. Armies march
on the roads and can be ambushed; the player can join any fight in person.

**C.H.A.S.E.** (Convoy Handling And Supply Execution) is a pre-war U.S. Army
logistics program on a holotape, written by **General Constantine Chase**, a
vain, precise, sarcastic logistics general who drove the Reds out of Anchorage
"with crates, not speeches". Chase never appears; his program does. Its Protocol
99 hands command to "the nearest American citizen": the player. The program
treats the player as a junior officer and judges everything by supply and roads.

**Who fights whom.** Not Enclave vs Brotherhood. The player's side is the
Minutemen (in Chase's eyes the player's faction is the U.S. Army, unless it is the
Brotherhood). Enemies: **Gunners** (a real army: they set up their own
checkpoints, fall back in order, their leaders radio for a second wave),
**raiders**, **super mutants**, **the Forged** (raiders with fire weapons),
**feral ghouls** and **mirelurks** (infestations that creep back), **deathclaws**
(roaming, rare, deadly). The Brotherhood, the Railroad and the Institute are
friends or foes depending on the player's quests.

**Lore rule.** The manual pages (section 1) were written before the war: no
Brahmin, Minutemen, raiders or anything post-war by name there. The live replies
(sections 2 to 6) are the program talking now: they may name them.

**Format rules.** Holotape page lines: at most 40 characters. Message box lines:
at most 60. Plain ASCII (no curly quotes or dashes). Short is better: these are
read in the middle of a fight.

## Bulletin board (what we need)

1. Manual pages in Chase's voice (lore, read at leisure): 9 pages, 4 of them new.
2. Holotape menus: page intros and button labels (5 pages).
3. Replies to orders: sent, refused, warnings, the order screen.
4. Battle plans: 9 names and one-line descriptions.
5. Checkpoint pages: the site screen, building, blowing up our own post.
6. Supply crate one-liners (Chase's error quips).

---

## 1. Manual pages (static holotape pages)

Long-form, read when the player opens them. Each page: up to 20 lines of 40
characters. The old writer's pages are in `docs/CHASE_TERMINAL.md` (NOW below
points to them).

### A-01 Boot screen
WHERE: first screen when the holotape starts.
SAY: program name, Gen. Chase not found, Protocol 99 gives command to the player.
LIMITS: up to 12 lines of 40.
NOW: see CHASE_TERMINAL.md "BOOT SCREEN".
WRITE HERE:
>

### A-02 A word from the General
SAY: who Chase is, why supply wins wars. Sets his voice.
LIMITS: up to 20 lines of 40.
NOW: see CHASE_TERMINAL.md "A WORD FROM THE GENERAL".
WRITE HERE:
>

### A-03 Supply routes
SAY: convoys travel real roads; take the safer long road; a burning truck costs you.
LIMITS: up to 20 lines of 40.
NOW: see CHASE_TERMINAL.md "SUPPLY ROUTES".
WRITE HERE:
>

### A-04 Threat assessment (the Threat Index)
SAY: every road is graded 0 to 5. One line per level, what it means for a convoy.
LIMITS: up to 20 lines of 40; the five level lines must each fit in one line.
NOW: see CHASE_TERMINAL.md "THREAT ASSESSMENT".
WRITE HERE:
>

### A-05 Checkpoints
SAY: posts on crossroads and bridges lower the danger of the roads around them;
small post, fortified post, bunker (bigger danger, bigger post); built by a
construction convoy from nearby settlements; quiet posts are left unmanned.
LIMITS: up to 20 lines of 40.
NOW: see CHASE_TERMINAL.md "CHECKPOINTS" (written before the tiers existed).
WRITE HERE:
>

### A-06 Battle doctrine (NEW)
SAY: armies march on roads, can be ambushed, fight on arrival; the General can
lead in person; plans matter and the enemy learns plans used too often; supply
lines (far from home your men fight worse); morale (men who break run).
LIMITS: up to 20 lines of 40.
WRITE HERE:
>

### A-07 Know your enemy (NEW)
SAY: one or two lines each: Gunners (an army: posts, orderly retreat, radio for
more men), raiders (break and scatter), super mutants (never run), the Forged
(burn what they take), feral ghouls (night, Glowing Ones, they come back),
mirelurks (nests multiply), deathclaws (rare, anywhere, run).
NOTE: written as if Chase's program classifies them now (allowed: section is live).
LIMITS: up to 20 lines of 40.
WRITE HERE:
>

### A-08 Enemy posts and feints (NEW)
SAY: Gunners build their own checkpoints; convoys go round them if the detour is
short, else push through; take a post (it becomes ours) or blow up our own before
it falls; a feint draws the enemy away from the real attack, but they learn it.
LIMITS: up to 20 lines of 40.
WRITE HERE:
>

### A-09 Distress signals (SOS)
SAY: an ambushed convoy fires a flare and radios; it holds for a while (longer if
well escorted); come and fight, or it is lost.
LIMITS: up to 20 lines of 40.
NOW: see CHASE_TERMINAL.md "DISTRESS SIGNALS".
WRITE HERE:
>

---

## 2. Holotape menus

Each page has an intro (body text) and buttons. Intro: up to 3 lines of 40.
Buttons: up to 30 characters each, an action the player understands at once.

### A-10 Main page intro
NOW: C.H.A.S.E. command holotape.
WRITE HERE:
>

### A-11 Main page buttons (5)
NOW: Orders / Battles under way / Reports / Establish checkpoint here / Checkpoints
WRITE HERE (one per line, same order):
>
>
>
>
>

### A-12 Orders page intro
SAY: pick the kind of order, then target, plan and troops; send.
NOW: Orders. Pick the kind, then target, plan and troops. Send.
WRITE HERE:
>

### A-13 Orders page buttons (14)
NOW, in order: Assault an enemy sector / Raid an enemy sector / Liberate a
settlement / Next target / Next plan / Troops: 5 / Troops: 10 / Troops: 20 /
Troops: half the pool / Troops: all / Send order / Clear target marker /
Take an enemy post / Feint at an enemy sector
WRITE HERE (14 lines, same order; keep the numbers 5, 10, 20):
>

### A-14 Battles page intro
NOW: Battles under way.
WRITE HERE:
>

### A-15 Battles page buttons (7)
NOW: Next battle / Next plan / Send the new plan / Retreat / Field commander:
none / Field commander: Preston Garvey / Field commander: Ronnie Shaw
WRITE HERE (7 lines; keep the two names):
>

### A-16 Reports page intro and buttons (6)
NOW intro: C.H.A.S.E. reports.
NOW buttons: Sectors / Battles / Threat assessment / Convoys / Checkpoints /
Logistics summary
WRITE HERE (intro, then 6 buttons):
>

### A-17 Checkpoints page intro and buttons (5)
NOW intro: Checkpoints. Pick a site, then build.
NOW buttons: Next site / Build checkpoint / Automatic checkpoints: on/off /
Next post of ours / Blow up that post
WRITE HERE (intro, then 5 buttons):
>

### A-18 Report headings
WHERE: first line of each report box.
NOW: SECTOR STATUS / FIELD REPORTS / C.H.A.S.E. THREAT INDEX / CHECKPOINTS /
(convoys) / (logistics summary)
LIMITS: 30 characters each.
WRITE HERE (6 lines):
>

---

## 3. Replies to orders

Message boxes, up to 6 lines of 60. Chase's dry voice, but the facts must be
clear first.

### A-19 The order screen (shown while choosing)
WHERE: after each button on the Orders page.
SHOWS (the game builds it; you may reword the labels): ORDER: {kind} / Target:
{place} ({n} of {total}) / Plan: {plan} / {plan description} / Troops: {men}
Minutemen (pool {pool}) / Win chance: about {percent} percent
WRITE HERE (the labels you want, one per line):
>

### A-20 Low chance warning (two places)
NOW: WARNING: likely to fail. / WARNING: about {percent} percent. This order is
likely to fail.
WRITE HERE (2 lines):
>

### A-21 No target
NOW: Target: none (no enemy sector) / (no settlement is occupied) / (no enemy post)
WRITE HERE (3 lines):
>

### A-22 Order refused
WHEN: no troops to send, or that target is already being fought.
NOW: C.H.A.S.E.: order refused. No troops to send, or it is already under way.
WRITE HERE:
>

### A-23 Cannot send (a plan that does not fit)
NOW: C.H.A.S.E.: cannot send. {reason}
({reason} is e.g. "Encircle needs about {n} men." / "{plan} does not suit this order.")
WRITE HERE (the line, and the two reasons):
>

### A-24 Army marching
WHEN: the order is sent; the army leaves the nearest settlement.
NOW: {kind} on {place}: army #{n} ({men} Minutemen) is marching. Arrives in
about {hours} h. Be there to lead it.
WRITE HERE:
>

### A-25 Battle started at once (no settlement to march from)
NOW: {kind} on {place} under way (#{n}, {plan}, {men} Minutemen).
WRITE HERE:
>

### A-26 Order kind names (5)
NOW: Assault / Raid / Liberate / Take enemy post / Feint
LIMITS: 20 characters.
WRITE HERE (5 lines):
>

### A-27 Battles page replies
NOW: C.H.A.S.E.: no battle under way. / Orders sent to #{n}: {plan}. / Retreat
ordered for #{n}. / C.H.A.S.E.: field commander set.
WRITE HERE (4 lines):
>

### A-28 The battle screen
SHOWS: BATTLE {i} of {total} / {place} / {status line} / New plan: {plan}
WRITE HERE (labels):
>

---

## 4. Battle plans

### A-29 Plan names and descriptions (9)
LIMITS: name up to 20 characters; description up to 45, one line.
NOW:
1. Frontal assault: Straight at them. Simple, costly.
2. Flank: Hit their side. Fewer losses.
3. Encircle: Surround them: none escape. Needs numbers.
4. Ambush: Wait for them in cover. Short.
5. Hit and run: Strike and pull out. Very short.
6. Feigned retreat: Fall back, draw them out, turn on them.
7. Night raid: Attack in the dark. Short.
8. Barrage: Castle guns first, then the assault.
9. Siege: Cut them off and wait. Slow, cheap.
WRITE HERE (9 lines, "Name: description"):
>

---

## 5. Checkpoint pages

### A-30 Checkpoint site screen
SHOWS: CHECKPOINT SITE / {place} ({n} of {total}) / Danger {d}: {tier} / Needs:
{materials} / From: {settlement} and nearby / Soldiers: {n} (pool {pool}) / By
convoy, then {hours} h to build. / Automatic checkpoints: {ON/OFF} ({n} built)
WRITE HERE (labels; keep the order):
>

### A-31 Site problems
NOW: None: every chokepoint is held. / The 5 nearest settlements lack some of it.
/ This checkpoint needs {n} soldiers. Not enough to spare. / C.H.A.S.E.: cannot
send the convoy (site taken, or no road).
WRITE HERE (4 lines):
>

### A-32 Construction convoy sent
NOW: Construction convoy #{n} left {settlement} for {place}. {men} soldiers. Then
{hours} h to build.
WRITE HERE:
>

### A-33 Tier names (3)
NOW: Small post / Fortified post / Bunker
WRITE HERE (3 lines):
>

### A-34 Automatic checkpoints on / off
NOW ON: Automatic checkpoints: ON. At most one a day, on the most dangerous
chokepoint: a convoy brings materials from a nearby workbench.
NOW OFF: Automatic checkpoints: OFF. The ones already built stay; quiet ones are
left unmanned.
WRITE HERE (2 boxes):
>

### A-35 Establish checkpoint here (player's own materials)
NOW: No bridge or crossroads within reach. A checkpoint in a field guards the
grass. / A checkpoint needs {n} wood, {n} steel and {n} concrete. / A checkpoint
needs {n} soldiers. None to spare. / Checkpoint established at {place}. {verdict}
/ {place} is already held.
NOW verdicts (one is picked at random): "Chokepoint secured. We own this mile." /
"A proper post. Watch the Threat Index drop."
WRITE HERE (5 lines, then 2 or more verdicts):
>

### A-36 Blowing up our own post
NOW: Our post at {place} ({n} of {total}), {men} men. Blow it up: nothing is left
for the enemy; the men come home. / C.H.A.S.E.: we hold no checkpoint. /
C.H.A.S.E.: {place} is not ours any more.
WRITE HERE (3 lines):
>

---

## 6. Supply crate one-liners

Chase's quips when a convoy cannot leave. One line of 60, then (in brackets) a
plain explanation the game adds.

### A-37 Crate errors (8)
NOW:
1. Not near a settlement on the road network: "If it is not on my map, it is mud."
2. Destination is the same settlement: "You are marching in a circle, soldier."
3. No road there: "Convoys require roads, not prayers."
4. Overloaded: "A broken axle wins no battles."
5. No carrier: "Assign a carrier or walk it yourself."
6. Empty crate: "Mules do not carry ambition."
7. Enemy holds a settlement: (no quip yet)
8. System failure: "Uplink dead. Blame the Pentagon."
WRITE HERE (8 lines):
>

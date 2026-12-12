# DPLC writing sheet B: radio messages, menus and objectives

For: writer B (what the player hears and clicks in the field). Writer A has the
C.H.A.S.E. holotape in a separate sheet. Write in the box under each item ("WRITE
HERE"), keep the `{words in braces}` exactly (the game fills them in), keep within
the limits. "NOW" is today's placeholder: replace it freely, or write KEEP.

## The mod in one page

**Dynamic Faction Patrol & Logistics Commander (DPLC)** is a war-and-logistics mod
for the Commonwealth. The player sends supply convoys (pack Brahmin, escorts)
between settlements on real roads, builds checkpoints on dangerous crossroads,
and, as General of the Minutemen, orders armies to take enemy ground. Armies march
on the roads and can be ambushed; the player can join any fight in person.

The voice in the field is **C.H.A.S.E.**, a pre-war U.S. Army logistics program
(written by the vain, precise General Constantine Chase) that reports by radio to
the player, its "officer". Radio lines are short, military, a touch dry; the facts
come first because they pop up in the corner during play.

**Who fights whom.** Not Enclave vs Brotherhood. The player's side is the
Minutemen. Enemies: **Gunners** (a real army: their own checkpoints, orderly
retreats, leaders who radio for a second wave), **raiders**, **super mutants**,
**the Forged** (fire weapons, burn what they take), **feral ghouls** and
**mirelurks** (infestations: they creep back into cleared ground, ghouls hunt at
night, Glowing Ones), **deathclaws** (rare, roam anywhere). The Brotherhood, the
Railroad and the Institute are friends or foes depending on the player's quests.

**Format rules.** Radio lines (corner notifications): one line, at most 60
characters including the names the game puts in (allow about 20 for a place
name). Menus: lines of 60, button labels of 25. Plain ASCII.

## Bulletin board (what we need)

1. Convoys: departure, delivery, ambush (SOS), repelled, overrun, cargo lost.
2. Armies on the march: under attack, beaten, arrived.
3. Battles: start, hourly report, end (won, lost, routed, fell back).
4. Morale: enemies break, Gunner leader calls a second wave, our men run.
5. Sectors: taken, counterattack, held, fallen, creatures back.
6. Settlements: attacked, held, fallen, liberated, uprisings, reprisals.
7. Checkpoints: building, ready, unmanned, taken, blown up; enemy posts; feints.
8. Creatures and other: Glowing One, cargo on the road, guns fired.
9. Menus with buttons: supply crate, escort, war alert, order confirm.
10. Quest objective lines.

---

## 1. Convoys

### B-01 Convoy departs
NOW: Convoy #{n} departs for {place}.
IN GAME (Justin Smith, edited for length and facts):
> Convoy #{n} has departed for {place}. Route is active.

### B-02 SOS (box with the alarm)
WHEN: a convoy is ambushed; a flare goes up, a radio alarm plays.
NOW: SOS: Convoy #{n} ambushed near {place} by {enemy}. Can hold about {hours} hours.
LIMITS: up to 2 lines of 60.
IN GAME (Justin Smith, edited for length and facts):
> MAYDAY: Convoy #{n} under heavy attack near {place}. Enemy: {enemy}.
> Holding for about {hours} hours. Requesting backup!

### B-03 Convoy repelled the attack
NOW: Convoy #{n} repelled the attack and is moving again.
IN GAME (Justin Smith, edited for length and facts):
> Convoy #{n} has held the line and is back underway.

### B-04 Convoy overrun (three cases)
NOW: Convoy #{n} was overrun. The {enemy} took the cargo. /
Convoy #{n} was overrun by {enemy}. The cargo lies on the road. (creatures) /
Convoy #{n}'s escort broke and ran.
IN GAME (Justin Smith, edited for length and facts):
> Convoy #{n} has been overrun. The {enemy} have seized the cargo.
> Convoy #{n} has been overrun by {enemy}. The cargo lies on the road.
> Convoy #{n}'s escort broke and ran. (placeholder kept)

### B-05 Delivered / returned
NOW: Convoy #{n} delivered to {place}. / Convoy #{n} returned its cargo.
IN GAME (Justin Smith, edited for length and facts):
> Convoy #{n} has arrived at {place}. Delivery confirmed.
> Convoy #{n} returned its cargo. (placeholder kept)

### B-06 Cargo on the road found
WHEN: the player comes near what a beaten convoy left on the road.
NOW: C.H.A.S.E.: the lost convoy's cargo is near.
IN GAME (Justin Smith, edited for length and facts):
> C.H.A.S.E. has detected cargo from a lost convoy nearby.

### B-07 Enemies use your stolen gear
WHEN: the player reaches the lair that took a convoy's weapons.
NOW: They're using your stolen gear.
IN GAME (Justin Smith, edited for length and facts):
> Minutemen equipment spotted in enemy hands. Recover it!

---

## 2. Armies on the march

### B-08 Army beat off an attack / was beaten on the march
NOW: Army #{n} beat off the attack and marches on. / Army #{n} was beaten on the
march by the {enemy}.
IN GAME (Justin Smith, edited for length and facts):
> Army #{n} has repelled the attack and resumes its march.
> Army #{n} was beaten on the march by the {enemy}. (placeholder kept)

### B-09 Army arrived
NOW: Army #{n} reached {place}. Battle #{b} begins. /
Army #{n} reached {place}: nothing left to fight. The men go home.
IN GAME (Justin Smith, edited for length and facts):
> Army #{n} has reached {place}. Battle #{b} begins.
> Army #{n} has reached {place}. No hostiles detected. The men return home.

---

## 3. Battles

### B-10 Battle begins
NOW: Battle #{b} begins at {place}.
IN GAME (Justin Smith, edited for length and facts):
> Battle #{b} has begun at {place}. Stand your ground!

### B-11 Hourly report
NOW: #{b} hour {h}: {ours} of ours, about {theirs} of theirs. Morale {m}.
IN GAME (Justin Smith, edited for length and facts):
> Battle #{b}, hour {h}: {ours} of ours, about {theirs} of theirs. Morale {m}.

### B-12 Battle ends (4 results)
NOW: Battle #{b} at {place} won. / ... lost. / ... lost: our men broke and ran. /
... over: we fell back in order.
IN GAME (Justin Smith, edited for length and facts):
> Victory! Battle #{b} at {place} is won. Regroup and treat the wounded.
> ... lost. / ... lost: our men broke and ran. / ... over: we fell back in order. (placeholders kept)

### B-13 The player arrives / leaves a battle in 3D
NOW: Battle #{b}: you are here. Lead them! / You left battle #{b}. The men fight
on without you.
IN GAME (Justin Smith, edited for length and facts):
> Battle #{b}: the General has arrived. Lead from the front!
> The General has departed battle #{b}. The troops fight on.

### B-14 Field commander wounded
NOW: Our field commander is wounded and will be out for a few days.
IN GAME (Justin Smith, edited for length and facts):
> Our field commander has been wounded and will be out for several days.

---

## 4. Morale in the fight

### B-15 Enemies break (by faction)
NOW: Their leader is down. The Gunners fall back! / The Gunners fall back in
order! / The {enemy} break and run! (raiders, the Forged)
IN GAME (Justin Smith, edited for length and facts):
> Their leader has been eliminated. The Gunners are falling back!
> The Gunners fall back in order! / The {enemy} break and run! (placeholders kept)

### B-16 Gunner leader calls a second wave
NOW: The Gunner leader radios for help. More are coming!
IN GAME (Justin Smith, edited for length and facts):
> Enemy transmission intercepted: a second Gunner wave is approaching!

### B-17 Our men run
NOW: Our men break and run! / Our escort breaks and runs!
IN GAME (Justin Smith, edited for length and facts):
> Morale has collapsed! Our men are fleeing the battlefield!
> Morale has collapsed! Our escort is fleeing!

### B-18 Glowing One
WHEN: ghouls ambush a convoy with a Glowing One among them.
NOW: Convoy #{n}: a Glowing One is with them!
IN GAME (Justin Smith, edited for length and facts):
> Convoy #{n}: a Glowing One is among the hostiles! Keep your distance.

---

## 5. Sectors (enemy ground)

### B-19 Sector taken (3 ways)
NOW: {sector} taken. The {enemy} are routed! / {sector} taken. The gunners fall
back in order. / {sector} taken. The {enemy} scatter.
IN GAME (Justin Smith, edited for length and facts):
> Minutemen have secured {sector}. The {enemy} are broken!
> Minutemen have secured {sector}. The Gunners fall back in order.
> Minutemen have secured {sector}. The {enemy} scatter.

### B-20 Counterattack coming / held / fallen / withdrawn
NOW: Counterattack on {sector} in {hours} h. / {sector} held. The attack was
beaten off. / {sector} has fallen. / We left {sector}. The garrison is safe.
IN GAME (Justin Smith, edited for length and facts):
> Enemy counterattack on {sector} in {hours} h. Prepare defensive positions!
> {sector} defended. The enemy assault has been repelled.
> {sector} has fallen. (placeholder kept)
> Minutemen have withdrawn from {sector}. The garrison is safe.

### B-21 Creatures are back
WHEN: a sector cleared of ghouls or mirelurks is theirs again.
NOW: {sector}: the {enemy} are back.
WRITE HERE:
>

---

## 6. Settlements

### B-22 Settlement attacked / held / fallen / withdrawn / free
NOW: Attack on {place} in {hours} h. / {place} held. The {enemy} were beaten off.
/ {place} has fallen to the {enemy}. / We left {place} to the {enemy}. The
garrison is safe. / {place} is free again.
IN GAME (Justin Smith, edited for length and facts):
> Attack on {place} in {hours} h.
> {place} held. The {enemy} were driven off.
> {place} has fallen to the {enemy}.
> We left {place} to the {enemy}. The garrison is safe.
> {place} is free again.

### B-23 Defending in person
NOW: The {enemy} are attacking {place}! / Already defending {place}.
IN GAME (Justin Smith, edited for length and facts):
> The {enemy} are attacking {place}! Move to defend!
> We are defending {place}. Hold your positions!

### B-24 Occupied settlement, uprisings
NOW: The {enemy} hold {place}. / The settlers of {place} are fighting. Help them!
/ The settlers broke out and joined the fight! / Uprising at {place}! The settlers
fight the {enemy}. / Uprising at {place} crushed by the {enemy}. / Reprisal at
{place}: {n} settlers killed.
IN GAME (Justin Smith, edited for length and facts):
> The six lines above, unchanged.

---

## 7. Checkpoints, enemy posts, feints

### B-25 Our checkpoints
NOW: Convoy #{n} is building the checkpoint at {place}. / Checkpoint at {place} is
ready. / Roads quiet: {place} post unmanned. / Enemy back: {place} post manned
again. / Checkpoint at {place} overrun. / Checkpoint at {place} taken by the
{enemy}. / Our post at {place} is blown up. The men fall back.
IN GAME (Justin Smith, edited for length and facts):
> The seven lines above, unchanged.

### B-26 Automatic checkpoint convoy
NOW: C.H.A.S.E.: convoy #{n} to build at {place}. / Materials from {settlement}
and nearby.
IN GAME (Justin Smith, edited for length and facts):
> C.H.A.S.E.: Convoy #{n} dispatched to build at {place}.
> Materials sourced from {settlement} and nearby areas.

### B-27 Enemy posts
NOW: The {enemy} set up a post at {place}. / The {enemy} pushed a post forward to
{place}. / The {enemy} post at {place} is destroyed. / The {enemy} left their
post at {place}. / The post at {place} is ours. {n} men hold it.
WRITTEN (Justin Smith):
> Enemy scouts report a new {enemy} position at {place}.
> The {enemy} are reinforcing their post at {place}.
> Minutemen forces have destroyed the {enemy} post at {place}.
> The {enemy} have abandoned their position at {place}.
> Our forces have secured {place}. {n} Minutemen hold the post.

IN GAME (edited: the scouts are ours; line 2 is a new post further forward; shorter):
> Scouts report a new {enemy} position at {place}.
> The {enemy} have advanced their post to {place}.
> Minutemen have destroyed the {enemy} post at {place}.
> The {enemy} have abandoned their position at {place}.
> Our forces have secured {place}. {n} Minutemen hold the post.

### B-28 Feint
NOW: Feint at {sector}: the {enemy} pull men from elsewhere for {hours} h.
WRITTEN (Justin Smith):
> C.H.A.S.E.: Feint operation at {sector} successful. Enemy units diverted for {hours} h.

IN GAME (edited: shorter):
> Feint at {sector} successful. Enemy units diverted for {hours} h.

### B-29 Castle guns fired
NOW: Castle guns fired near {place}. Shells left: {n}.
WRITTEN (Justin Smith):
> Castle artillery engaged targets near {place}. Ammunition remaining: {n} shells.

IN GAME (edited: settlements have guns too, not only the Castle):
> Artillery engaged targets near {place}. Ammunition remaining: {n} shells.

---

## 8. Menus with buttons

Boxes with buttons. Text lines up to 60; buttons up to 25. `%.0f` and `%.1f` are
numbers the game fills in: keep them in the same order. `<Alias=...>` is a place
name: keep it.

### B-30 Supply crate menu
NOW text: C.H.A.S.E. supply crate. / Destination: <Alias=DestChosen> / Escort
power: %.0f. Morale: %.0f
NOW buttons: Dispatch convoy / Change destination / Escort / Escort gear / Open
crate / Cancel
WRITE HERE (3 text lines, then 6 buttons):
>

### B-31 Escort menu
NOW text: Minutemen: %.0f (%.0f available) / Synths: %.0f (%.0f available) /
Settlers: %.0f. Next settler: level %.0f, gear %.0f / Escort power: %.0f /
Morale: %.0f
NOW buttons: Add Minuteman / Remove Minuteman / Add synth / Remove synth / Next
settler / Take this settler / Clear settlers / Back
WRITE HERE (5 text lines, then 8 buttons):
>

### B-32 War alert (enemy attacks a sector or settlement)
NOW text: C.H.A.S.E. war alert. / Counterattack on <Alias=WarSector>. / Hold
chance %.0f percent. Fight in %.1f hours.
NOW buttons: Defend / Withdraw
WRITE HERE (3 text lines, then 2 buttons):
>

### B-33 Order confirm
NOW text: C.H.A.S.E. order. / Target: <Alias=OrderLocation> / Troops: %.0f
Minutemen. Win chance about %.0f percent. / Send it?
NOW buttons: Send / Cancel
WRITE HERE (4 text lines, then 2 buttons):
>

---

## 9. Quest objectives (Pip-Boy, Quests tab)

### B-34 Objective lines
LIMITS: up to 50 characters; keep `<Alias=...>`.
NOW: SOS objective (convoy in trouble): (placeholder) / C.H.A.S.E. target:
<Alias=OrderLocation> / Liberate occupied settlements / Defend
<Alias=DefendLocation>
WRITE HERE (4 lines):
>

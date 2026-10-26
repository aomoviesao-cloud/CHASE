# C.H.A.S.E. terminal text

Body text for the terminal / holotape entries, authored in the Creation Kit.
Live data (threat, convoys, stats) comes from `DPLC:Terminal` message boxes, because
FO4 terminal pages cannot display dynamic strings.

Lines are kept under 40 characters to fit the terminal without wrapping.

## Boot screen

```
ROBCO INDUSTRIES (TM) TERMLINK PROTOCOL
U.S. ARMY LOGISTICS COMMAND - ALASKAN FRONT

PROGRAM: C.H.A.S.E.
(Convoy Handling And Supply Execution)
FIELD MANUAL FM 77-1, REVISION 9
AUTHOR: GEN. CONSTANTINE CHASE
REVISIONS 2-9: GEN. CONSTANTINE CHASE

> CHAIN OF COMMAND ............ NO SIGNAL
> LAST CONTACT ................ 10.23.2077
> ASSIGNING COMMAND TO NEAREST OFFICER...
> DONE. WELCOME, GENERAL.
```

## Main menu → fragment

| Menu item | Fragment calls |
|---|---|
| A Word From The General | (static page) |
| Supply Routes | (static page) |
| Convoy Status | `DPLC:Terminal.ShowConvoys()` |
| Threat Assessment | static page, then `DPLC:Terminal.ShowThreat()` |
| Checkpoints | static page, then `DPLC:Terminal.ShowChokepoints()` |
| Establish Checkpoint Here | `DPLC:Terminal.EstablishCheckpointHere()` |
| Logistics Summary | `DPLC:Terminal.ShowStats()` |
| Distress Signals | (static page) |
| Field Notes - CLASSIFIED | (static page) |

## A Word From The General

```
Soldier.

If you are reading this, you have been
entrusted with the doctrine that is winning
the Alaskan War. My doctrine.

Historians will say wars are won by brave
men. They are wrong. Wars are won by brave
men who have ammunition. And ammunition
goes where I tell it to go.

The name of this program is an acronym.
That it spells my name is a coincidence
I have chosen not to correct.

Study this manual. If you find an error,
you are mistaken.

- Gen. Constantine Chase
```

## Supply Routes

```
Supplies do not teleport. Only the enemy
believes in miracles, and the enemy is
losing.

Every convoy travels by road. Roads have
bridges. Bridges have chokepoints.
Chokepoints have ambushes.

A convoy sent in a straight line through
hostile territory is not a convoy.
It is a donation.

Plan your routes. Then let me check them.
(In my absence, check them twice.)
```

## Threat Assessment

```
Each road segment is rated on the CHASE
INDEX of Hostile Activity:

1 - Secure. Send the cooks.
2 - Patrolled. Send the cooks with rifles.
3 - Contested. Expect losses in transit.
4 - Hostile. Expect losses of the convoy.
5 - Lethal. Even I would hesitate.

    (I would not hesitate.)

NOTE: Every rifle you lose is a rifle
pointed back at you. Captured cargo WILL
be used by the enemy. Retrieve it.
```

## Checkpoints

```
Four men on the right bridge are worth a
battalion in the wrong valley.

I said that at the Yukon Briefing.
It received eleven minutes of applause.
I counted.

Establish checkpoints at bridges and
crossroads. Each one lowers the threat
rating of the roads it watches.
```

## Distress Signals

```
RED FLARE ......... Convoy under attack
GREEN FLARE ....... Enemy repelled
RADIO SOS ......... Convoy cannot hold

When a convoy calls for help, answer.
The men in that convoy are carrying
your bullets.
```

## Field Notes - CLASSIFIED

```
ENTRY 114
Requested a larger portrait for the mess
hall. The current one fails to capture
the jaw.

ENTRY 115
Sent a copy of FM 77-1 to the President.
Second copy to the Smithsonian. Third copy
for my personal library, signed.

ENTRY 116
Talk of the bombs again in Washington.
If it happens, this manual must survive.
Someone will need to know how it's done.

Ideally, they will also know who did it
first.
```

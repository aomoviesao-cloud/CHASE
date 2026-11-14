# How long can an SOS wait? (input for balance.json)

Measured 2026-10-26 from Fallout4.esm (read-only). No balance values changed.

## Inputs

- Player speeds from `Player_Default_MT` (MOVT): walk 92.6, **run 373**,
  **sprint 500** world units per second.
- Default timescale 20: 1 game hour = 180 real seconds.
- Real positions of workshop references (REFR DATA), e.g.
  `SanctuaryWorkshopREF` (-79048, 89587), `CastleWorkshopRef` (49563, -46795).
- "Path 1.4x" = straight-line distance x 1.4 for roads, hills and detours.
  Fights on the way are not included.

## Travel time from Sanctuary, in game hours

| To | Distance (units) | Run, straight | Run, path 1.4x | Sprint, straight |
|---|---:|---:|---:|---:|
| Red Rocket | 13,282 | 0.20 | 0.28 | 0.15 |
| Starlight Drive-In | 48,221 | 0.72 | 1.01 | 0.54 |
| Graygarden | 79,468 | 1.18 | 1.66 | 0.88 |
| Covenant | 84,524 | 1.26 | 1.76 | 0.94 |
| The Castle | 187,459 | 2.79 | 3.91 | 2.08 |
| Spectacle Island | 218,613 | 3.26 | 4.56 | 2.43 |

Flare range (`FlareVisibleDistance` 12000 units): 0.18 h running, 0.25 h with
the path factor.

## What the current balance gives

`hold = baseHoldHours x defense / attack`, clamped to
[`minHoldHours`, `maxHoldHours`] = [0.25, 6]. With `baseHoldHours` 1.0 the test
convoy (escort 10) got 0.3 to 0.6 h: enough only when the player is already
within flare range (about 1 real minute).

## Reading the table

- 1 game hour covers roughly one neighbouring settlement on foot.
- About 2 game hours covers most of the north-west network (Sanctuary to
  Lexington and Corvega) on foot.
- About 4 game hours is needed to cross the network (Sanctuary to The Castle).

## Decision: dynamic hold

When an SOS starts, `DPLC:Controller` measures the player's distance to it and
calls `DPLC:Plugin.SetSOSDistance`. The deadline becomes now + hold, with

```
hold = clamp(travel x sosHoldMargin x (1 + winChance), minHoldHours, maxHoldHours)
travel = max(distance x sosPathFactor / sosRunSpeed,      (running the road)
             distance / sosWalkSpeed)                     (fast travel)
         x timescale / 3600                               (game hours)
```

- Fast travel passes game time as if the player walked the straight line (walk
  92.6 units a second), about three times the run by road, so it is the travel
  time that usually counts. The first version scaled the hold by 2 x win chance
  and fast travel always arrived too late; the hold is now never shorter than the
  way there.
- Even fight (win chance 0.5): 1.65x travel. Strong escort (0.8): about 2x.
  Weak escort (0.1): about 1.2x. Defaults: margin 1.1, hold within [0.5, 12] h.
- Player in another worldspace (indoors): travel = `sosUnknownTravelHours` (2).
- Timescale is read from the game (GLOB TimeScale), so time mods are handled.
- An ambush that starts and ends within one tick (sleeping, waiting) never asks
  for the player; it is reported only.
- Tunables live in `balance.json` (`sosRunSpeed`, `sosPathFactor`,
  `sosHoldMargin`, `sosUnknownTravelHours`); `baseHoldHours` still sets the
  first hold before the distance is known (one tick).

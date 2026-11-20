Scriptname DPLC:DistantFX Hidden
{Modular helper extracted from DPLC:Controller.}

int Function BurstForm(DPLC:Controller ctl) global
    float r = Utility.RandomFloat()
    if r < 0.35
        return 0x0001F8C5  ; ExplosionGrenadeShell
    elseif r < 0.6
        return 0x000FD3AA  ; ExplosionMissileShell
    elseif r < 0.85
        return 0x000E574F  ; fragGrenadeExplosion
    endif
    return 0x000AE812      ; MinArtilleryExplosion (the big one, now rarer)
EndFunction

int Function SmokeForm(DPLC:Controller ctl) global
    float r = Utility.RandomFloat()
    if r < 0.35
        return 0x001DA026  ; FXFireMedSmokey01: fire and smoke
    elseif r < 0.65
        return 0x000D5E82  ; FXSmokeLargeClose01: thick smoke
    elseif r < 0.9
        return 0x00246746  ; FXFirePrydwenSmokey: a burning wreck
    endif
    return 0x001DA026      ; (wall flames dropped 2026-11-12: heavy on FPS)
EndFunction

float Function HeadingOf(DPLC:Controller ctl, float afDx, float afDy) global
    if afDy == 0.0
        if afDx >= 0.0
            return 90.0
        endif
        return 270.0
    endif
    float h = Math.atan(afDx / afDy)
    if afDy < 0.0
        h += 180.0
    elseif afDx < 0.0
        h += 360.0
    endif
    return h
EndFunction

float[] Function NearestDistantBattle(DPLC:Controller ctl, Actor akPlayer) global
    float[] spots = DPLC:Plugin.BattleSpots()
    float[] best = new float[0]
    float bestDist = ctl.DISTANT_MAX as float
    int i = 0
    while i + 3 < spots.Length
        float d = DPLC:WorldData.PlayerDist(ctl, spots[i], spots[i + 1])
        if d >= ctl.DISTANT_MIN && d <= bestDist
            bestDist = d
            best = new float[3]
            best[0] = spots[i]
            best[1] = spots[i + 1]
            best[2] = spots[i + 3]
        endif
        i += 4
    endwhile
    return best
EndFunction

float[] Function TowardBattle(DPLC:Controller ctl, Actor akPlayer, float afX, float afY, float afDistance, float afSide) global
    float dx = afX - ctl.PTickX
    float dy = afY - ctl.PTickY
    float len = Math.Sqrt(dx * dx + dy * dy)
    float[] p = new float[2]
    if len < 1.0
        return p
    endif
    dx /= len
    dy /= len
    p[0] = ctl.PTickX + dx * afDistance + dy * afSide
    p[1] = ctl.PTickY + dy * afDistance - dx * afSide
    return p
EndFunction

bool Function OurVertibirds(DPLC:Controller ctl) global
    int bos = DPLC:Plugin.FactionStandingOf("brotherhood")
    return bos == 1 || bos == 4  ; friendly, or destroyed (Preston's vertibirds)
EndFunction

Function CheckDistantBattle(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    TickDistantObjects(ctl, player)
    if !ctl.PTickOutdoors || ctl.PBattle3DId != 0
        ctl.PGunfireLeft = 0  ; the player is in the fight now, or inside: its own sounds
        return
    endif
    float[] battle = NearestDistantBattle(ctl, player)
    if battle.Length < 3
        ctl.PDistantQuietTicks += 1
        ctl.PGunfireLeft = 0
        if ctl.PDistantQuietTicks > 2
            ClearDistantBattle(ctl)  ; the battle is over
        endif
        return
    endif
    ctl.PDistantQuietTicks = 0
    float dist = DPLC:WorldData.PlayerDist(ctl, battle[0], battle[1])
    if (dist / 1000.0) as int != ctl.PDistantLoggedAt
        ctl.PDistantLoggedAt = (dist / 1000.0) as int
        DPLC:Plugin.NoteDiagnostic("Distant battle effects: battle " + (dist as int) + " away")
    endif
    ; Seen in game 2026-11-12/13: shell bursts in mid-air, a vertibird hanging still,
    ; thin smoke, and gunfire that stayed in one spot and kept going after the battle
    ; (auto-fire sounds loop until stopped). Now everything is at the battle itself,
    ; on its ground (while that ground is loaded): fires with a tall plume over them,
    ; explosions now and then, and single shots in bursts.
    ; Measured 2026-11-13: ~150 ms a tick, the ground being searched for every effect.
    ; Now up to GROUND_SPOTS spots are found once per battle (one per tick) and every
    ; fire, plume and explosion is set on one of them.
    if dist <= ctl.DISTANT_SMOKE_MAX
        if ctl.PGroundCount == 0 || Math.Abs(ctl.PGroundForX - battle[0]) > 500.0 || Math.Abs(ctl.PGroundForY - battle[1]) > 500.0
            if ctl.PGroundCount > 0
                ClearDistantBattle(ctl)  ; another battle: its own ground
            endif
            ctl.PGroundCount = 0
            ctl.PGroundForX = battle[0]
            ctl.PGroundForY = battle[1]
        endif
        if ctl.PGroundCount < ctl.GROUND_SPOTS
            FindGroundSpot(ctl, battle)
        endif
        if ctl.PGroundCount > 0
            if !ctl.PDistantPlume
                ctl.PDistantPlume = PlaceOnGround(ctl, 0, PlumeForm(ctl))
                ctl.PDistantPlumeTicks = ctl.SMOKE_TICKS * 2
            endif
            if !ctl.PDistantSmoke
                ctl.PDistantSmoke = PlaceOnGround(ctl, 0, FireForm(ctl))
                ctl.PDistantSmokeTicks = ctl.SMOKE_TICKS
            endif
            if Utility.RandomFloat() < 0.35
                PlaceOnGround(ctl, Utility.RandomInt(0, ctl.PGroundCount - 1), BoomForm(ctl))  ; goes by itself
            endif
        endif
    endif
    if dist <= ctl.DISTANT_GUNFIRE_MAX && ctl.PGunfireLeft <= 0 && Utility.RandomFloat() < 0.8
        StartGunfire(ctl, player, battle, dist)
    endif
EndFunction

Function FindGroundSpot(DPLC:Controller ctl, float[] afBattle) global
    if !ctl.PGroundX || ctl.PGroundX.Length != ctl.GROUND_SPOTS
        ctl.PGroundX = new float[3]
        ctl.PGroundY = new float[3]
        ctl.PGroundZ = new float[3]
    endif
    ctl.PDistantCursor = DPLC:WorldData.SetMarker(ctl, ctl.PDistantCursor)
    if !ctl.PDistantCursor
        return
    endif
    float spread = 200.0 + ctl.PGroundCount * 300.0  ; the first in the middle, the others around
    float wantX = afBattle[0] + Utility.RandomFloat(-spread, spread)
    float wantY = afBattle[1] + Utility.RandomFloat(-spread, spread)
    ctl.PDistantCursor.SetPosition(wantX, wantY, ctl.PTickZ)
    ctl.PDistantCursor.MoveToNearestNavmeshLocation()
    float x = ctl.PDistantCursor.GetPositionX()
    float y = ctl.PDistantCursor.GetPositionY()
    if Math.Sqrt((x - wantX) * (x - wantX) + (y - wantY) * (y - wantY)) > 1500.0
        return
    endif
    ctl.PGroundX[ctl.PGroundCount] = x
    ctl.PGroundY[ctl.PGroundCount] = y
    ctl.PGroundZ[ctl.PGroundCount] = ctl.PDistantCursor.GetPositionZ()
    ctl.PGroundCount += 1
EndFunction

ObjectReference Function PlaceOnGround(DPLC:Controller ctl, int aiSpot, int aiForm) global
    Form fx = Game.GetFormFromFile(aiForm, "Fallout4.esm")
    if !fx || !ctl.PDistantCursor || aiSpot >= ctl.PGroundCount
        return None
    endif
    ctl.PDistantCursor.SetPosition(ctl.PGroundX[aiSpot], ctl.PGroundY[aiSpot], ctl.PGroundZ[aiSpot])
    return ctl.PDistantCursor.PlaceAtMe(fx, 1, false, false, true)
EndFunction

int Function PlumeForm(DPLC:Controller ctl) global
    if Utility.RandomFloat() < 0.5
        return 0x00212E6F  ; SmokeDiamondCityReactor
    endif
    return 0x0021113D  ; SmokeSaugusFoundry
EndFunction

int Function FireForm(DPLC:Controller ctl) global
    if Utility.RandomFloat() < 0.5
        return 0x001DA028  ; FXFireBigWallFlames
    endif
    return 0x001DA026  ; FXFireMedSmokey01
EndFunction

int Function BoomForm(DPLC:Controller ctl) global
    float roll = Utility.RandomFloat()
    if roll < 0.15
        return 0x00089706  ; ExplosionAutomotiveCar05Stage3 (a wreck goes up)
    elseif roll < 0.4
        return 0x001D412E  ; ExplosionMolotovCocktail
    endif
    return 0x000E574F  ; fragGrenadeExplosion
EndFunction

Function StartGunfire(DPLC:Controller ctl, Actor akPlayer, float[] afBattle, float afDist) global
    float out = afDist
    if out > ctl.GUNFIRE_EARSHOT
        out = ctl.GUNFIRE_EARSHOT
    endif
    float[] at = TowardBattle(ctl, akPlayer, afBattle[0], afBattle[1], out, Utility.RandomFloat(-300.0, 300.0))
    ctl.PGunfireSpot = DPLC:WorldData.SetMarker(ctl, ctl.PGunfireSpot)
    if !ctl.PGunfireSpot
        return
    endif
    ctl.PGunfireSpot.SetPosition(at[0], at[1], ctl.PTickZ + 100.0)
    ctl.PGunfireGunners = afBattle[2] == 1.0
    ctl.PGunfireLeft = Utility.RandomInt(4, 10)
    ctl.StartTimer(Utility.RandomFloat(0.1, 1.5), ctl.GUNFIRE_TIMER)
EndFunction

Function FireDistantShot(DPLC:Controller ctl) global
    if ctl.PGunfireLeft <= 0 || !ctl.PGunfireSpot
        ctl.PGunfireLeft = 0
        return
    endif
    ctl.PGunfireLeft -= 1
    int id = 0x0001326E  ; WPNRifleLaserMusketFire (ours)
    float roll = Utility.RandomFloat()
    if roll < 0.55
        if ctl.PGunfireGunners
            id = 0x002044AA  ; WPNRifleAFireSemi (combat rifle)
            if roll < 0.12
                id = 0x000195AE  ; WPNShotgunAFire
            endif
        else
            id = 0x0001DC64  ; WPNRifleHandmadePipeAFire
            if roll < 0.15
                id = 0x000195AE  ; WPNShotgunAFire
            elseif roll < 0.25
                id = 0x00055F98  ; WPNPistolHandmadeRevolverAFire
            endif
        endif
    elseif roll < 0.7
        id = 0x000EE6B8  ; WPNRifleHuntingAFire, on our side
    endif
    Sound shot = Game.GetFormFromFile(id, "Fallout4.esm") as Sound
    if shot
        shot.Play(ctl.PGunfireSpot)
    endif
    if ctl.PGunfireLeft > 0
        float gap = Utility.RandomFloat(0.12, 0.25)  ; rapid shots: a burst
        if Utility.RandomFloat() < 0.3
            gap = Utility.RandomFloat(0.6, 2.0)  ; a pause between bursts
        endif
        ctl.StartTimer(gap, ctl.GUNFIRE_TIMER)
    endif
EndFunction

Function StartVertibirdPass(DPLC:Controller ctl, Actor akPlayer, float[] afBattle) global
    Form bird = Game.GetFormFromFile(0x00028A1D, "Fallout4.esm")  ; Vertibird01 (static)
    if !bird
        return
    endif
    float side = ctl.VERTIBIRD_CLEAR + 1500.0
    if Utility.RandomFloat() < 0.5
        side = -side
    endif
    ; From behind the player, sideways, across to the battle's side of the sky.
    float[] from = TowardBattle(ctl, akPlayer, afBattle[0], afBattle[1], -3000.0, side)
    float[] to = TowardBattle(ctl, akPlayer, afBattle[0], afBattle[1], 9000.0, side)
    float z = ctl.PTickZ + 2200.0
    ctl.PDistantCursor.SetPosition(from[0], from[1], z)
    ctl.PDistantVertibird = ctl.PDistantCursor.PlaceAtMe(bird, 1, false, false, true)
    if !ctl.PDistantVertibird
        return
    endif
    float heading = HeadingOf(ctl, to[0] - from[0], to[1] - from[1])
    ctl.PDistantVertibird.SetAngle(0.0, 0.0, heading)
    ctl.PDistantVertibird.TranslateTo(to[0], to[1], z + 300.0, 0.0, 0.0, heading, 1400.0)
    ctl.PDistantVertibirdTicks = 10  ; 12000 units at 1400 a second, then gone
    ctl.PDistantVertibirdStartX = ctl.PDistantVertibird.GetPositionX()
    ctl.PDistantVertibirdStartY = ctl.PDistantVertibird.GetPositionY()
    DPLC:Plugin.NoteDiagnostic("Distant battle: vertibird pass from " + (from[0] as int) + ", " + (from[1] as int) + " heading " + (heading as int))
EndFunction

Function TickDistantObjects(DPLC:Controller ctl, Actor akPlayer) global
    if ctl.PDistantPlume
        ctl.PDistantPlumeTicks -= 1
        if ctl.PDistantPlumeTicks <= 0 || (ctl.PGroundCount > 0 && DPLC:WorldData.PlayerDist(ctl, ctl.PGroundX[0], ctl.PGroundY[0]) < 1200.0)
            RemoveEffect(ctl, ctl.PDistantPlume)
            ctl.PDistantPlume = None
        endif
    endif
    if ctl.PDistantSmoke
        ctl.PDistantSmokeTicks -= 1
        if ctl.PDistantSmokeTicks <= 0 || (ctl.PGroundCount > 0 && DPLC:WorldData.PlayerDist(ctl, ctl.PGroundX[0], ctl.PGroundY[0]) < 1200.0)
            RemoveEffect(ctl, ctl.PDistantSmoke)
            ctl.PDistantSmoke = None
        endif
    endif
    if ctl.PDistantVertibird
        ctl.PDistantVertibird.StopTranslation()
        RemoveEffect(ctl, ctl.PDistantVertibird)
        ctl.PDistantVertibird = None
    endif
EndFunction

Function RemoveEffect(DPLC:Controller ctl, ObjectReference akRef) global
    if akRef
        akRef.Disable()
        akRef.Delete()
    endif
EndFunction

Function ClearDistantBattle(DPLC:Controller ctl) global
    ctl.PGroundCount = 0
    RemoveEffect(ctl, ctl.PDistantPlume)
    ctl.PDistantPlume = None
    RemoveEffect(ctl, ctl.PDistantSmoke)
    ctl.PDistantSmoke = None
    if ctl.PDistantVertibird
        ctl.PDistantVertibird.StopTranslation()
        RemoveEffect(ctl, ctl.PDistantVertibird)
        ctl.PDistantVertibird = None
    endif
    ctl.PGunfireLeft = 0
EndFunction

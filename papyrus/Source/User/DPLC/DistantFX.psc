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
    float[] spots = DPLC:Plugin.BattleSpotsEx()
    float[] best = new float[0]
    float bestDist = ctl.DISTANT_MAX as float
    float minDist = ctl.DISTANT_MIN as float  ; read once (each ctl.X is a call)
    int i = 0
    while i + 3 < spots.Length
        float d = DPLC:WorldData.PlayerDist(ctl, spots[i], spots[i + 1])
        if d >= minDist && d <= bestDist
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
    ; Now up to GROUND_SPOTS spots are found once per battle (from the ground data, see
    ; FindGroundSpot) and every fire, plume and explosion is set on one of them.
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
                BoomAt(ctl, Utility.RandomInt(0, ctl.PGroundCount - 1), dist)  ; goes by itself
            endif
        endif
    endif
    if dist <= ctl.DISTANT_GUNFIRE_MAX && ctl.PGunfireLeft <= 0 && Utility.RandomFloat() < 0.8
        StartGunfire(ctl, player, battle, dist)
    endif
EndFunction

; The distant-battle cursor, placed once in the Commonwealth (SetMarker). Every user of it
; brings it there first and then only moves it with SetPosition, so it never leaves the
; worldspace: it is not taken back to the anchor before each use (a frame each time).
ObjectReference Function Cursor(DPLC:Controller ctl) global
    ObjectReference c = ctl.PDistantCursor
    if !c
        c = DPLC:WorldData.SetMarker(ctl, None)
        ctl.PDistantCursor = c
    endif
    return c
EndFunction

; Seen 2026-11-27: 300-400 ms every tick of a distant battle. A spot was looked for by
; moving the cursor there and settling it on the navmesh (about ten frames), and a far
; battle's cells are not loaded, so the navmesh step often failed and it was tried again
; every tick. Now all the spots come from the ground data in one tick (GroundAt: no frame
; waits, the same ground Ground.Settle finds first); only where the data does not know the
; ground (water, off the grids) is one spot settled the old way.
Function FindGroundSpot(DPLC:Controller ctl, float[] afBattle) global
    float[] gx = ctl.PGroundX
    float[] gy = ctl.PGroundY
    float[] gz = ctl.PGroundZ
    if gx == None || gx.Length != ctl.GROUND_SPOTS || gy == None || gz == None
        gx = new float[3]
        gy = new float[3]
        gz = new float[3]
        ctl.PGroundX = gx
        ctl.PGroundY = gy
        ctl.PGroundZ = gz
    endif
    int want = gx.Length
    int count = ctl.PGroundCount
    float pz = ctl.PTickZ
    int tries = 0
    while count < want && tries < 8
        float spread = 200.0 + count * 300.0  ; the first in the middle, the others around
        float wantX = afBattle[0] + Utility.RandomFloat(-spread, spread)
        float wantY = afBattle[1] + Utility.RandomFloat(-spread, spread)
        float g = DPLC:Plugin.GroundAt(wantX, wantY, pz)
        if g > -999998.0
            gx[count] = wantX
            gy[count] = wantY
            gz[count] = g
            count += 1
        endif
        tries += 1
    endwhile
    ctl.PGroundCount = count
    if count == 0
        FindGroundSpotSettled(ctl, afBattle)
    endif
EndFunction

; The old way, for ground the data does not know: the cursor settled there.
Function FindGroundSpotSettled(DPLC:Controller ctl, float[] afBattle) global
    if Cursor(ctl) == None
        return
    endif
    float spread = 200.0 + ctl.PGroundCount * 300.0  ; the first in the middle, the others around
    float wantX = afBattle[0] + Utility.RandomFloat(-spread, spread)
    float wantY = afBattle[1] + Utility.RandomFloat(-spread, spread)
    ctl.PDistantCursor.SetPosition(wantX, wantY, ctl.PTickZ)
    DPLC:Ground.Settle(ctl.PDistantCursor)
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
    ObjectReference c = Cursor(ctl)
    if !fx || !c || aiSpot >= ctl.PGroundCount
        return None
    endif
    c.SetPosition(ctl.PGroundX[aiSpot], ctl.PGroundY[aiSpot], ctl.PGroundZ[aiSpot])
    return c.PlaceAtMe(fx, 1, false, false, true)
EndFunction

; An explosion on one of the ground spots and its boom, delayed by the distance. Nothing
; is kept of it, so the explosion and the sound are queued without waiting for them
; (CallFunctionNoWait): one frame (the cursor's move) instead of three. The cursor is not
; moved again before they run (the next use is a tick later).
Function BoomAt(DPLC:Controller ctl, int aiSpot, float afDist) global
    Form fx = Game.GetFormFromFile(BoomForm(ctl), "Fallout4.esm")
    ObjectReference c = Cursor(ctl)
    if !fx || !c || aiSpot >= ctl.PGroundCount
        return
    endif
    float x = ctl.PGroundX[aiSpot]
    float y = ctl.PGroundY[aiSpot]
    float z = ctl.PGroundZ[aiSpot]
    c.SetPosition(x, y, z)
    Var[] place = new Var[5]
    place[0] = fx
    place[1] = 1
    place[2] = false
    place[3] = false
    place[4] = true
    c.CallFunctionNoWait("PlaceAtMe", place)
    Var[] boom = new Var[4]
    boom[0] = x
    boom[1] = y
    boom[2] = z
    boom[3] = afDist
    Utility.CallGlobalFunctionNoWait("DPLC:Plugin", "PlayDelayedArtilleryBoom", boom)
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
    ; placed once in the Commonwealth, then only moved there (used outdoors only): not taken
    ; back to the anchor each time (a frame)
    ObjectReference spot = ctl.PGunfireSpot
    if !spot
        spot = DPLC:WorldData.SetMarker(ctl, None)
        ctl.PGunfireSpot = spot
        if !spot
            return
        endif
    endif
    spot.SetPosition(at[0], at[1], ctl.PTickZ + 100.0)
    int fcode = afBattle[2] as int
    ctl.PGunfireFactionCode = fcode
    ctl.PGunfireGunners = fcode == 1
    ctl.PGunfireBattleX = afBattle[0]
    ctl.PGunfireBattleY = afBattle[1]
    float bz = ctl.PTickZ
    if ctl.PGroundCount > 0 && ctl.PGroundZ && ctl.PGroundZ.Length > 0
        bz = ctl.PGroundZ[0]
    endif
    ctl.PGunfireBattleZ = bz
    ctl.PGunfireLeft = Utility.RandomInt(4, 10)
    ctl.StartTimer(Utility.RandomFloat(0.1, 1.5), ctl.GUNFIRE_TIMER)
EndFunction

; One shot of a burst (its own timer). The sound and the tracer's shot are queued without
; waiting (CallFunctionNoWait): two frames a shot instead of five, as the shots run beside
; the tick and their waits held it up (2026-11-27).
Function FireDistantShot(DPLC:Controller ctl) global
    ObjectReference spot = ctl.PGunfireSpot
    if ctl.PGunfireLeft <= 0 || !spot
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
        Var[] from = new Var[1]
        from[0] = spot
        shot.CallFunctionNoWait("Play", from)
    endif
    if ctl.PTickOutdoors && ctl.PBattle3DId == 0
        float bdist = DPLC:WorldData.PlayerDist(ctl, ctl.PGunfireBattleX, ctl.PGunfireBattleY)
        if bdist >= 2000.0 && bdist <= 8000.0
            FireBallisticTracer(ctl, roll >= 0.55)
        endif
    endif
    if ctl.PGunfireLeft > 0
        float gap = Utility.RandomFloat(0.12, 0.25)  ; rapid shots: a burst
        if Utility.RandomFloat() < 0.3
            gap = Utility.RandomFloat(0.6, 2.0)  ; a pause between bursts
        endif
        ctl.StartTimer(gap, ctl.GUNFIRE_TIMER)
    endif
EndFunction

Function FireBallisticTracer(DPLC:Controller ctl, bool abOurs) global
    float[] vec = DPLC:Plugin.BattleVolleyVector(ctl.PGunfireBattleX, ctl.PGunfireBattleY, ctl.PGunfireBattleZ, 900.0, 140.0, 360.0)
    if !vec || vec.Length < 6
        return
    endif
    ; (no IsDeleted check, a frame each shot: it is only deleted by ClearBallisticMarkers,
    ; which sets it to None)
    ObjectReference shooter = ctl.PDistantShooter
    if !shooter
        shooter = DPLC:WorldData.SetMarker(ctl, None)
        ctl.PDistantShooter = shooter
        if !shooter
            return
        endif
    endif
    int weapId = 0x0001DACF  ; LaserMusket (Minutemen)
    int ammoId = 0x000C1897  ; AmmoFusionCell
    if !abOurs
        int fc = ctl.PGunfireFactionCode
        if fc == 1
            if Utility.RandomFloat() < 0.15
                weapId = 0x00100AE9  ; PlasmaGun
                ammoId = 0x0001DBB7  ; AmmoPlasmaCartridge
            else
                weapId = 0x000DF42E  ; CombatRifle
                ammoId = 0x0001F66A  ; Ammo45Caliber
            endif
        elseif fc == 2
            weapId = 0x00024F55  ; PipeGun
            ammoId = 0x0004CE87  ; Ammo38Caliber
        elseif fc == 3
            weapId = 0x0009983B  ; LaserGun
            ammoId = 0x000C1897  ; AmmoFusionCell
        elseif fc == 4
            weapId = 0x001633CC  ; InstituteLaserGun
            ammoId = 0x000C1897  ; AmmoFusionCell
        else
            weapId = 0x0000463F  ; AssaultRifle (Super Mutants / other)
            ammoId = 0x0001F278  ; Ammo556
        endif
    endif
    Weapon weap = Game.GetFormFromFile(weapId, "Fallout4.esm") as Weapon
    Ammo shotAmmo = Game.GetFormFromFile(ammoId, "Fallout4.esm") as Ammo
    if weap && shotAmmo
        shooter.SetPosition(vec[0], vec[1], vec[2])
        DPLC:Plugin.PlaceRefTransform(shooter, vec[0], vec[1], vec[2], vec[3], vec[4], vec[5])
        FireNoWait(weap, shooter, shotAmmo)  ; the next shot moves the shooter 0.12 s later at the soonest
    endif
EndFunction

; Weapon.Fire queued without waiting for its frame.
Function FireNoWait(Weapon akWeapon, ObjectReference akFrom, Ammo akAmmo) global
    Var[] args = new Var[2]
    args[0] = akFrom
    args[1] = akAmmo
    akWeapon.CallFunctionNoWait("Fire", args)
EndFunction

bool Function FireDistressFlare(DPLC:Controller ctl, float afX, float afY, float afZ) global
    if !ctl.PTickOutdoors
        return false
    endif
    if DPLC:WorldData.PlayerDist(ctl, afX, afY) > ctl.FlareVisibleDistance
        return false
    endif
    float[] vec = DPLC:Plugin.FlareAimVector(afX, afY, afZ)
    if !vec || vec.Length < 6
        return false
    endif
    ; placed once in the Commonwealth, then only moved there (flares fire outdoors only):
    ; not taken back to the anchor each time (a frame); the shot itself queued (a frame)
    ObjectReference marker = ctl.PFlareMarker
    if !marker
        marker = DPLC:WorldData.SetMarker(ctl, None)
        ctl.PFlareMarker = marker
    endif
    Weapon flareWep = Game.GetFormFromFile(0x001025AC, "Fallout4.esm") as Weapon
    Ammo flareAmmo = Game.GetFormFromFile(0x001025AE, "Fallout4.esm") as Ammo
    if !marker
        return false
    endif
    marker.SetPosition(vec[0], vec[1], vec[2])
    marker.SetAngle(vec[3], vec[4], vec[5])
    if flareWep && flareAmmo
        FireNoWait(flareWep, marker, flareAmmo)
    endif
    ; The original projectile can be hard to see when fired from an invisible marker.
    ; A moving, emissive flare is visible above the ambush and is cleaned up on a timer.
    Form litFlare = Game.GetFormFromFile(0x000A1339, "Fallout4.esm")  ; FlareEmergencyLight
    if !litFlare
        return flareWep != None && flareAmmo != None
    endif
    ObjectReference flareVisual = marker.PlaceAtMe(litFlare, 1, false, false, true)
    if !flareVisual
        return false
    endif
    ClearDistressFlare(ctl)
    flareVisual.SetPosition(vec[0], vec[1], vec[2])
    flareVisual.TranslateTo(vec[0], vec[1], vec[2] + 1500.0, 0.0, 0.0, 0.0, 850.0)
    ctl.PDistressFlareVisual = flareVisual
    ctl.PDistressFlareUntil = Utility.GetCurrentRealTime() + 12.0
    DPLC:Plugin.NoteDiagnostic("Distress flare rising at " + (vec[0] as int) + ", " + (vec[1] as int))
    return true
EndFunction

Function ClearDistressFlare(DPLC:Controller ctl) global
    ObjectReference flareVisual = ctl.PDistressFlareVisual
    if flareVisual
        flareVisual.DisableNoWait()
        flareVisual.Delete()
    endif
    ctl.PDistressFlareVisual = None
    ctl.PDistressFlareUntil = 0.0
EndFunction

Function ClearBallisticMarkers(DPLC:Controller ctl) global
    ClearDistressFlare(ctl)
    ctl.PSOSFlareConvoy = 0
    if ctl.PDistantShooter
        ctl.PDistantShooter.DisableNoWait()
        ctl.PDistantShooter.Delete()
        ctl.PDistantShooter = None
    endif
    if ctl.PArtillerySkyMarker
        ctl.PArtillerySkyMarker.DisableNoWait()
        ctl.PArtillerySkyMarker.Delete()
        ctl.PArtillerySkyMarker = None
    endif
    if ctl.PFlareMarker
        ctl.PFlareMarker.DisableNoWait()
        ctl.PFlareMarker.Delete()
        ctl.PFlareMarker = None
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
        akRef.DisableNoWait()  ; (no fade either way; Disable waited for it)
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

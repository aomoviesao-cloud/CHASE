Scriptname DPLC:Ground Hidden
{One rule for everything the mod puts in the world (2026-11-21): it stands on the real
 ground, as a thing dropped from just above where it was set would land (ground.json, from
 Fallout4.esm: the landscape and the floors laid on it). Men then step onto the navmesh
 there, but never up onto a roof or off somewhere else (seen at Neponset Park: a Gunner on
 a house roof, pieces in the air). Where the ground is not known (indoors, another
 worldspace, off the data, under water) the navmesh decides, as before.
 Each Papyrus call on a reference waits for a frame: where it stands and the ground there
 come in one DLL call (RefSpot), so a man costs about 4 frames, not 11.}

; Men of akBase at each [x, y, z, heading] of afXYZH, placed by the DLL in one call (each man
; one by one waited about five frames: a battle of 25 took 4 s). On known ground they stand on
; it; the others are settled here. Where the DLL places none (nativeActorSpawn off, or a man it
; could not make) they come one by one at akAt, as before. abOnGround false: exactly at z (a
; roof, a cover spot read from the navmesh).
Actor[] Function SpawnMen(ActorBase akBase, float[] afXYZH, ObjectReference akAt, bool abOnGround = true) global
    Actor[] men = new Actor[0]
    if !akBase || afXYZH == None
        return men
    endif
    int n = afXYZH.Length / 4
    if n > 30
        n = 30
    endif
    int[] got = DPLC:Plugin.SpawnActorsBatch(akBase, afXYZH, abOnGround)
    bool batch = got != None && got.Length >= 2
    int i = 0
    while i < n
        Actor man = None
        bool known = false
        if batch && i * 2 + 1 < got.Length && got[i * 2] != 0
            man = Game.GetForm(got[i * 2]) as Actor
            known = got[i * 2 + 1] == 1
        endif
        if man
            if !known && abOnGround
                Settle(man)
            endif
        elseif akAt
            man = akAt.PlaceActorAtMe(akBase)
            if man
                man.SetPosition(afXYZH[i * 4], afXYZH[i * 4 + 1], afXYZH[i * 4 + 2])
                man.SetAngle(0.0, 0.0, afXYZH[i * 4 + 3])
                if abOnGround
                    Settle(man)
                endif
            endif
        endif
        if man
            men.Add(man)
        endif
        i += 1
    endwhile
    return men
EndFunction

; Adds [x, y, z, heading] to afXYZH (not None).
Function AddSpot(float[] afXYZH, float afX, float afY, float afZ, float afHeading) global
    afXYZH.Add(afX)
    afXYZH.Add(afY)
    afXYZH.Add(afZ)
    afXYZH.Add(afHeading)
EndFunction

; akRef is already set down roughly where it should be (SetPosition / MoveTo).
; abMan: an actor or a marker men walk to (onto the navmesh); else a piece (on the ground).
; Returns true when the real ground was known.
bool Function Settle(ObjectReference akRef, bool abMan = true) global
    float[] at = Place(akRef, abMan, false)
    return at.Length >= 4 && at[3] > 0.5
EndFunction

; As Settle, and where it ended up: [x, y, z, 1 if the real ground was known, else 0]
; (empty for None), so the caller needs no more calls to ask.
float[] Function Place(ObjectReference akRef, bool abMan = true, bool abWhere = true) global
    float[] empty = new float[0]
    if !akRef
        return empty
    endif
    float[] at = DPLC:Plugin.RefSpot(akRef)  ; [x, y, z, ground]
    if at.Length < 4 || at[3] < -999998.0 || Math.Abs(at[3] - at[2]) > 600.0
        if at.Length >= 4
            ; Unknown ground or elevated deck/tabletop: try live physics raycast before navmesh fallback.
            float hitZ = DPLC:Plugin.RaycastGround(at[0], at[1], at[2], 180.0, 500.0)
            if hitZ > -999998.0
                float rx = at[0]
                float ry = at[1]
                float[] hitOut = new float[4]
                hitOut[0] = rx
                hitOut[1] = ry
                hitOut[2] = hitZ
                hitOut[3] = 1.0
                akRef.SetPosition(rx, ry, hitZ)
                if abMan
                    akRef.MoveToNearestNavmeshLocation()
                    float[] nav = DPLC:Plugin.RefSpot(akRef)
                    if nav.Length >= 3
                        float ndx = nav[0] - rx
                        float ndy = nav[1] - ry
                        if Math.Abs(nav[2] - hitZ) > 180.0 || ndx * ndx + ndy * ndy > 250.0 * 250.0
                            akRef.SetPosition(rx, ry, hitZ)
                        else
                            hitOut[0] = nav[0]
                            hitOut[1] = nav[1]
                            hitOut[2] = nav[2]
                        endif
                    endif
                endif
                return hitOut
            endif
        endif
        ; not known, or far from where it was set (a bridge deck)
        akRef.MoveToNearestNavmeshLocation()
        if !abWhere  ; the caller does not ask where (Settle): no more calls
            return empty
        endif
        float[] moved = DPLC:Plugin.RefSpot(akRef)
        if moved.Length >= 4
            moved[3] = 0.0
        endif
        return moved
    endif
    float x = at[0]
    float y = at[1]
    float g = at[3]
    float[] out = new float[4]
    out[0] = x
    out[1] = y
    out[2] = g
    out[3] = 1.0
    akRef.SetPosition(x, y, g)
    if abMan
        akRef.MoveToNearestNavmeshLocation()
        float[] now = DPLC:Plugin.RefSpot(akRef)  ; [x, y, z, ground, on a known surface]
        if now.Length >= 5
            float dx = now[0] - x
            float dy = now[1] - y
            ; up on something: fine when that is a known surface (a street or a yard laid
            ; over the land, from below which it was set), not a roof
            bool up = now[2] > g + 150.0 && now[4] < 0.5
            if up || now[2] < g - 300.0 || dx * dx + dy * dy > 250.0 * 250.0
                akRef.SetPosition(x, y, g)  ; the navmesh was a roof, a pit or elsewhere: the ground here
            else
                out[0] = now[0]
                out[1] = now[1]
                out[2] = now[2]
            endif
        endif
    endif
    return out
EndFunction

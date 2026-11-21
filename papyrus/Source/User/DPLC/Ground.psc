Scriptname DPLC:Ground Hidden
{One rule for everything the mod puts in the world (2026-11-21): it stands on the real
 ground, as a thing dropped from just above where it was set would land (ground.json, from
 Fallout4.esm: the landscape and the floors laid on it). Men then step onto the navmesh
 there, but never up onto a roof or off somewhere else (seen at Neponset Park: a Gunner on
 a house roof, pieces in the air). Where the ground is not known (indoors, another
 worldspace, off the data, under water) the navmesh decides, as before.}

; The real ground at x, y from just above z, or a value below -999998 when not known.
; Outdoors in the Commonwealth only (akWhere tells where).
float Function GroundAt(ObjectReference akWhere, float afX, float afY, float afZ) global
    if !akWhere || akWhere.IsInInterior() || akWhere.GetWorldSpace() != Game.GetFormFromFile(0x0000003C, "Fallout4.esm") as WorldSpace
        return -1000000.0
    endif
    return DPLC:Plugin.GroundAt(afX, afY, afZ)
EndFunction

; akRef is already set down roughly where it should be (SetPosition / MoveTo).
; abMan: an actor or a marker men walk to (onto the navmesh); else a piece (on the ground).
; Returns true when the real ground was known.
bool Function Settle(ObjectReference akRef, bool abMan = true) global
    if !akRef
        return false
    endif
    float x = akRef.GetPositionX()
    float y = akRef.GetPositionY()
    float z = akRef.GetPositionZ()
    float g = GroundAt(akRef, x, y, z)
    if g < -999998.0 || Math.Abs(g - z) > 600.0  ; not known, or far from where it was set (a bridge deck)
        akRef.MoveToNearestNavmeshLocation()
        return false
    endif
    akRef.SetPosition(x, y, g)
    if abMan
        akRef.MoveToNearestNavmeshLocation()
        float dx = akRef.GetPositionX() - x
        float dy = akRef.GetPositionY() - y
        float nz = akRef.GetPositionZ()
        if nz > g + 150.0 || nz < g - 300.0 || dx * dx + dy * dy > 250.0 * 250.0
            akRef.SetPosition(x, y, g)  ; the navmesh was a roof, a pit or elsewhere: the ground here
        endif
    endif
    return true
EndFunction

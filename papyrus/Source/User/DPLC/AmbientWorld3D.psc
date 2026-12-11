Scriptname DPLC:AmbientWorld3D Hidden
{Modular helper extracted from DPLC:Controller.}

Function CheckMarchers(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    bool outdoors = ctl.PTickOutdoors
    if ctl.PVisibleMarch != 0
        float[] at = DPLC:Plugin.ConvoyPosition(ctl.PVisibleMarch)
        Actor lead = MarchLead(ctl)
        bool gone = at.Length < 5 || !outdoors || (ctl.PActiveSOS == ctl.PVisibleMarch && ctl.PActiveSOSEngaged) || !lead
        ; out of sight only when both the war's column and the men he sees are far (the men
        ; may lag behind the war's position: never take them away in front of him)
        if !gone && DPLC:WorldData.PlayerDist(ctl, at[0], at[1]) > ctl.MARCH_HIDE && lead.GetDistance(player) > ctl.MARCH_HIDE
            gone = true
        endif
        if gone
            HideMarchers(ctl)
        elseif at[3] != ctl.PMarchGoalX || at[4] != ctl.PMarchGoalY
            MarchOn(ctl, at)  ; the next crossroads on its route
        elseif ctl.PMarchGoal
            ; the next leg while the lead man is still on this one: the column never halts at a
            ; leg's end to wait for the next tick
            ; the next leg a few steps before this one's end: the column turns as it comes to a
            ; corner, not after standing on it (2026-12-11: it walked up to each point, then turned)
            if lead.GetDistance(ctl.PMarchGoal) <= 220.0
                if WaypointReached(ctl, lead, 230.0)
                    ctl.PMarchWaypointIndex += 1  ; else the leg was cut short: the rest of it now
                endif
                ctl.PMarchStalls = 0
                if ctl.PMarchWaypointIndex * 3 + 2 >= ctl.PMarchWaypoints.Length
                    MarchOn(ctl, at)  ; out of waypoints short of the crossroads: new ones from here
                else
                    WalkMarchersToLeg(ctl, at)
                endif
            elseif !lead.IsInCombat()
                float dx = lead.GetPositionX() - ctl.PMarchLastX
                float dy = lead.GetPositionY() - ctl.PMarchLastY
                if dx * dx + dy * dy < ctl.MARCH_STALL_MOVE * ctl.MARCH_STALL_MOVE
                    ctl.PMarchStalls += 1
                    if ctl.PMarchStalls == 1 || ctl.PMarchStalls % 5 == 0
                        DPLC:Plugin.NoteDiagnostic("March #" + ctl.PVisibleMarch + ": stood still at " + (lead.GetPositionX() as int) + ", " + (lead.GetPositionY() as int) + " (" + ctl.PMarchStalls + "), walking on")
                    endif
                    if ctl.PMarchStalls % 3 == 0
                        WalkMarchersToLeg(ctl, at)
                    endif
                endif
            endif
        endif
        if lead
            ctl.PMarchLastX = lead.GetPositionX()
            ctl.PMarchLastY = lead.GetPositionY()
        endif
        return
    endif
    if !outdoors
        return
    endif
    int[] ids = DPLC:Plugin.MarchIds()
    int i = 0
    while i < ids.Length
        float[] at = DPLC:Plugin.ConvoyPosition(ids[i])
        if at.Length >= 5 && ids[i] != ctl.PActiveSOS && DPLC:WorldData.PlayerDist(ctl, at[0], at[1]) <= ctl.MARCH_SHOW
            ShowMarchers(ctl, ids[i], at)
            return
        endif
        i += 1
    endwhile
EndFunction

Function ShowMarchers(DPLC:Controller ctl, int aiMarch, float[] afAt) global
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    ctl.PDistantCursor = DPLC:WorldData.SetMarker(ctl, ctl.PDistantCursor)
    if !soldier || !ctl.PDistantCursor
        return
    endif
    ctl.PDistantCursor.SetPosition(afAt[0], afAt[1], afAt[2])
    if afAt.Length < 6 || afAt[5] == 0.0
        DPLC:Ground.Settle(ctl.PDistantCursor)
    endif
    int men = Math.Ceiling(DPLC:Plugin.ConvoyTroops(aiMarch))
    if men > ctl.MARCH_MAX
        men = ctl.MARCH_MAX
    endif
    float cx = ctl.PDistantCursor.GetPositionX()
    float cy = ctl.PDistantCursor.GetPositionY()
    float cz = ctl.PDistantCursor.GetPositionZ()
    float[] spots = new float[0]
    int k = 0
    while k < men
        DPLC:Ground.AddSpot(spots, cx + Utility.RandomFloat(-150.0, 150.0), cy + Utility.RandomFloat(-150.0, 150.0), cz, 0.0)
        k += 1
    endwhile
    ctl.PMarchers = DPLC:Ground.SpawnMen(soldier, spots, ctl.PDistantCursor)
    AssignNamedSoldiers(ctl.PMarchers, -1, DPLC:Plugin.ConvoyDestination(aiMarch), 0, 2)
    ctl.PVisibleMarch = aiMarch
    ctl.PMarchGoalX = 0.0
    ctl.PMarchGoalY = 0.0
    ctl.PMarchStalls = 0
    ctl.PMarchCrowded = false
    ctl.PMarchLastX = cx
    ctl.PMarchLastY = cy
    DPLC:Plugin.NoteDiagnostic("March #" + aiMarch + " shown: " + ctl.PMarchers.Length + " men at " + (cx as int) + ", " + (cy as int) + ", next crossroads " + (afAt[3] as int) + ", " + (afAt[4] as int))
    MarchOn(ctl, afAt)
EndFunction

; The lead man is within afNear of the waypoint itself (not only of the end of a leg cut short).
bool Function WaypointReached(DPLC:Controller ctl, Actor akLead, float afNear = 450.0) global
    float[] wps = ctl.PMarchWaypoints
    int wi = ctl.PMarchWaypointIndex * 3
    if wi < 0 || wi + 2 >= wps.Length
        return true
    endif
    float dx = akLead.GetPositionX() - wps[wi]
    float dy = akLead.GetPositionY() - wps[wi + 1]
    return dx * dx + dy * dy <= afNear * afNear
EndFunction

; The first of the column still standing (the one the others follow), None if none is.
Actor Function MarchLead(DPLC:Controller ctl) global
    Actor[] men = ctl.PMarchers
    int k = 0
    while k < men.Length
        if men[k] && !men[k].IsDead()
            return men[k]
        endif
        k += 1
    endwhile
    return None
EndFunction

Function MarchOn(DPLC:Controller ctl, float[] afAt) global
    ctl.PMarchGoalX = afAt[3]
    ctl.PMarchGoalY = afAt[4]
    ; from where the men are, not from the war's position (they may lag behind it)
    float fx = afAt[0]
    float fy = afAt[1]
    float fz = afAt[2]
    Actor lead = MarchLead(ctl)
    if lead
        fx = lead.GetPositionX()
        fy = lead.GetPositionY()
        fz = lead.GetPositionZ()
    endif
    ctl.PMarchWaypoints = DPLC:Plugin.ConvoyWaypoints(ctl.PVisibleMarch, fx, fy, fz)
    ctl.PMarchWaypointIndex = 0
    WalkMarchersToLeg(ctl, afAt)
EndFunction

Function WalkMarchersToLeg(DPLC:Controller ctl, float[] afAt) global
    ctl.PMarchGoal = DPLC:WorldData.SetMarker(ctl, ctl.PMarchGoal)
    if !ctl.PMarchGoal
        return
    endif
    float[] wps = ctl.PMarchWaypoints
    int wi = ctl.PMarchWaypointIndex * 3
    if wi < 0 || wi + 2 >= wps.Length
        return
    endif
    float gx = wps[wi]
    float gy = wps[wi + 1]
    float gz = wps[wi + 2]
    float[] spot = new float[4]
    spot[0] = gx
    spot[1] = gy
    spot[2] = gz
    float[] live = DPLC:Plugin.NavmeshSpots(spot)
    if live.Length < 4 || live[3] == 0.0
        return  ; the next cell may still be loading
    endif
    float dx = live[0] - gx
    float dy = live[1] - gy
    if dx * dx + dy * dy > 1600.0 || Math.Abs(live[2] - gz) > 120.0
        return  ; do not snap the column over a gap or onto a different deck
    endif
    float ground = DPLC:Plugin.RaycastGround(live[0], live[1], live[2], 64.0, 96.0)
    if ground < -999998.0
        return
    endif
    ctl.PMarchGoal.SetPosition(live[0], live[1], live[2])
    Actor lead = MarchLead(ctl)
    ; The walk: a package to the linked reference, which the game keeps them on (a
    ; PathToReference order is dropped by their own package after a few steps; 2026-12-04: a
    ; column met on the road still stood, 400 units in ten looks).
    ; - CK part Y (Marchers, DPLC_March): at a walk, weapons in hand; a man shot at fights
    ;   (the game's combat takes over the package) and walks on after it.
    ; - else the Fleeing alias's run-off package (CK part Q), slowed, weapons drawn; it ignores
    ;   combat, so a man in a fight is taken off it and fights.
    ; All the column linked in one DLL call; per man only EvaluatePackage is left to the script.
    RefCollectionAlias crowd = DPLC:MoraleAndCrowd.MarchCrowd(ctl)
    bool marchPackage = crowd != None
    if !marchPackage
        crowd = DPLC:MoraleAndCrowd.FleeCrowd(ctl)
    endif
    Actor[] men = ctl.PMarchers
    if !crowd
        Var[] args = new Var[2]
        args[0] = ctl.PMarchGoal
        args[1] = 0.0  ; a walk
        int w = 0
        while w < men.Length
            if men[w] && !men[w].IsDead()
                men[w].CallFunctionNoWait("PathToReference", args)
            endif
            w += 1
        endwhile
        return
    endif
    int[] st = DPLC:Plugin.LinkGroupTo(men, ctl.PMarchGoal, marchPackage)
    bool addAll = !ctl.PMarchCrowded
    ActorValue speedAV = None
    if addAll && !marchPackage
        speedAV = DPLC:MoraleAndCrowd.SpeedMultAV(ctl)
    endif
    int k = 0
    while k < men.Length
        int s = 0
        if k < st.Length
            s = st[k]
        endif
        Actor m = men[k]
        if s == 2 && !marchPackage
            ; in a fight: off the run-off package (its link already cleared), he fights
            crowd.RemoveRef(m)
            m.EvaluatePackage()
            ctl.PMarchCrowded = false  ; put back on it at the next leg
            addAll = false
        elseif s != 0
            if addAll
                crowd.AddRef(m)
                if speedAV
                    m.SetValue(speedAV, ctl.MARCH_RUNOFF_SPEED)
                    m.DrawWeapon()
                endif
            endif
            m.EvaluatePackage()
        endif
        k += 1
    endwhile
    if addAll
        ctl.PMarchCrowded = true
    endif
EndFunction

; Off the walking package (handed to a battle, or taken away): back on their own, they fight.
Function MarchersOffPackage(DPLC:Controller ctl, Actor[] akMen) global
    RefCollectionAlias crowd = DPLC:MoraleAndCrowd.MarchCrowd(ctl)
    bool marchPackage = crowd != None
    if !marchPackage
        crowd = DPLC:MoraleAndCrowd.FleeCrowd(ctl)
    endif
    ctl.PMarchCrowded = false
    if !crowd
        return
    endif
    ActorValue speedAV = None
    if !marchPackage
        speedAV = DPLC:MoraleAndCrowd.SpeedMultAV(ctl)
    endif
    int[] st = DPLC:Plugin.LinkGroupTo(akMen, None, true)  ; links cleared in one call
    int k = 0
    while k < akMen.Length
        Actor m = akMen[k]
        if m
            crowd.RemoveRef(m)
            if k < st.Length && st[k] != 0
                if speedAV
                    m.SetValue(speedAV, 100.0)  ; the march's slower pace off
                endif
                m.EvaluatePackage()
            endif
        endif
        k += 1
    endwhile
EndFunction

Function HideMarchers(DPLC:Controller ctl) global
    RefCollectionAlias crowd = DPLC:MoraleAndCrowd.MarchCrowd(ctl)
    if !crowd
        crowd = DPLC:MoraleAndCrowd.FleeCrowd(ctl)
    endif
    ctl.PMarchCrowded = false
    int k = 0
    while crowd && k < ctl.PMarchers.Length
        if ctl.PMarchers[k]
            crowd.RemoveRef(ctl.PMarchers[k])  ; out of the collection, or it stays in the save
        endif
        k += 1
    endwhile
    k = 0
    while k < ctl.PMarchers.Length
        if ctl.PMarchers[k]
            if !ctl.PMarchers[k].IsDead()
                DPLC:Plugin.UnregisterSoldier3D(ctl.PMarchers[k])
            endif
            ctl.PMarchers[k].Disable()
            ctl.PMarchers[k].Delete()
        endif
        k += 1
    endwhile
    ctl.PMarchers = new Actor[0]
    ctl.PVisibleMarch = 0
    ctl.PMarchWaypoints = new float[0]
    ctl.PMarchWaypointIndex = 0
EndFunction

; Toggles precombine-safe vanilla enemy camp clutter (gore bags, cages, trophies) around
; a site or inside the current interior cell. Uses DisableNoWait / EnableNoWait only.
Function CleanOrRestoreClutter(DPLC:Controller ctl, float afX, float afY, float afRadius, bool abClean, bool abInterior) global
    ; the super mutants' scrap sheets, beams and brackets close roof holes: never taken, and those
    ; an older sweep took are put back (2026-12-06: the sky showed through Faneuil Hall's ceiling)
    int[] back = DPLC:Plugin.SiteClutterToPutBack(afX, afY, afRadius, abInterior)
    int limit = 128
    if abInterior
        limit = 6  ; the next interior pass picks up the rest
    endif
    int b = 0
    while b < back.Length && b < limit
        ObjectReference piece = Game.GetFormFromFile(back[b], "Fallout4.esm") as ObjectReference
        if piece
            piece.EnableNoWait()
        endif
        b += 1
    endwhile
    int[] ids = DPLC:Plugin.SiteClutterRefs(afX, afY, afRadius, abClean, abInterior)
    int changed = 0
    int k = 0
    while k < ids.Length && k + b < limit
        ObjectReference r = Game.GetFormFromFile(ids[k], "Fallout4.esm") as ObjectReference
        if r
            if abClean
                r.DisableNoWait()
            else
                r.EnableNoWait()
            endif
            changed += 1
        endif
        k += 1
    endwhile
    if changed > 0
        if abClean
            DPLC:Plugin.NoteDiagnostic("Site clutter: disabled " + changed + " refs (interior " + abInterior + ")")
        else
            DPLC:Plugin.NoteDiagnostic("Site clutter: restored " + changed + " refs (interior " + abInterior + ")")
        endif
    endif
EndFunction

Function CheckHeldSectors(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    bool outdoors = ctl.PTickOutdoors
    if ctl.PHeldShown >= 0
        if !outdoors || DPLC:Plugin.ZoneGarrison(ctl.PHeldShown) < 1.0 || !ctl.PHeldAnchor || DPLC:WorldData.PlayerDist(ctl, ctl.PHeldX, ctl.PHeldY) > ctl.HELD_HIDE
            HideHeld(ctl)
        else
            return
        endif
    endif
    if !outdoors
        int st = DPLC:Plugin.InteriorSectorState()
        if st == 1
            CleanOrRestoreClutter(ctl, 0.0, 0.0, 0.0, true, true)
        elseif st == -1
            CleanOrRestoreClutter(ctl, 0.0, 0.0, 0.0, false, true)
        endif
        return
    endif
    if ctl.PBattle3DId != 0
        return
    endif
    int zone = DPLC:Plugin.HeldZoneNear(ctl.PTickX, ctl.PTickY, ctl.HELD_SHOW)
    if zone >= 0
        ShowHeld(ctl, zone)
        return
    endif
    int enemyZone = DPLC:Plugin.NearestZone(ctl.PTickX, ctl.PTickY, true)
    if enemyZone >= 0 && !DPLC:Plugin.ZoneVacant(enemyZone)
        float[] ez = DPLC:Plugin.ZonePosition(enemyZone)
        if ez.Length >= 2 && DPLC:WorldData.PlayerDist(ctl, ez[0], ez[1]) <= 3200.0
            CleanOrRestoreClutter(ctl, ez[0], ez[1], 3200.0, false, false)
        endif
    endif
EndFunction

Function ShowHeld(DPLC:Controller ctl, int aiZone) global
    DPLC:Plugin.NoteDiagnostic("Held sector placing: " + DPLC:Plugin.ZoneName(aiZone))
    float[] at = DPLC:HolotapeUI.ZoneTargetPoint(ctl, aiZone)
    ctl.PHeldAnchor = DPLC:WorldData.SetMarker(ctl, ctl.PHeldAnchor)
    ; read the Controller once: each ctl.X is a call (seen 2026-11-20: ~1 s to show a camp)
    ObjectReference anchor = ctl.PHeldAnchor
    if at.Length < 3 || !anchor
        return
    endif
    CleanOrRestoreClutter(ctl, at[0], at[1], 3200.0, true, false)
    DPLC:Plugin.PerfMark("HeldClutter")  ; the parts of placing a camp timed apart (perf log)
    int perPost = ctl.HELD_PER_POST
    int maxPosts = ctl.HELD_POSTS
    int maxMen = ctl.HELD_MAX
    float snapMax = ctl.HELD_SNAP_MAX
    float postGap = ctl.HELD_POST_GAP
    ctl.PHeldX = at[0]
    ctl.PHeldY = at[1]
    anchor.SetPosition(at[0], at[1], at[2])
    DPLC:Ground.Settle(anchor)
    ctl.PHeldShown = aiZone
    ObjectReference[] camp = new ObjectReference[0]
    ctl.PHeldCamp = camp  ; the same array: added to below
    Actor[] heldMen = new Actor[0]
    ctl.PHeldMen = heldMen  ; the same array: added to below
    ; The camp laid out from the place itself (2026-11-24); the simple camp below only when
    ; there is no plan (no flat clear ground, or no world data).
    if ShowHeldCamp(ctl, aiZone, at, anchor, camp, heldMen)
        return
    endif
    ; Seen in game 2026-11-12 (Mass Bay): the whole garrison stood in one spot. Now the
    ; main camp holds the flag and the men are shared among outposts spread across
    ; the sector (one more post for every HELD_PER_POST men, up to HELD_POSTS).
    float garrison = DPLC:Plugin.ZoneGarrison(aiZone)
    int posts = 1 + (garrison as int) / perPost
    if posts > maxPosts
        posts = maxPosts
    endif
    ObjectReference[] spots = new ObjectReference[1]
    spots[0] = anchor
    ; Seen 2026-11-13 (Back Street Apparel): our men took long to appear. They are put at
    ; the camp first; the outposts are found and built afterwards.
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    int men = Math.Ceiling(garrison)
    if men > maxMen
        men = maxMen
    endif
    float[] manSpots = new float[0]
    int m = 0
    while m < men
        DPLC:Ground.AddSpot(manSpots, at[0] + Utility.RandomFloat(-400.0, 400.0), at[1] + Utility.RandomFloat(-400.0, 400.0), at[2], Utility.RandomFloat(0.0, 360.0))
        m += 1
    endwhile
    Actor[] placed = DPLC:Ground.SpawnMen(soldier, manSpots, anchor)
    m = 0
    while m < placed.Length
        heldMen.Add(placed[m])
        m += 1
    endwhile
    AssignNamedSoldiers(heldMen, aiZone, "", 0, 3)
    float[] area = DPLC:Plugin.ZoneArea(aiZone)
    if area.Length >= 3 && posts > 1
        float reach = area[2] * 0.45
        if reach > 2500.0
            reach = 2500.0
        elseif reach < 1200.0
            reach = 1200.0
        endif
        ; Seen 2026-11-12 (Back Street Apparel): outposts stood on the river bank. A spot
        ; over water snaps to the far shore or the bank: one that moved more than
        ; HELD_SNAP_MAX when snapped is tried at other angles, then left out.
        float turn = Utility.RandomFloat(0.0, 360.0)
        int p = 1
        while p < posts
            ObjectReference spot = DPLC:WorldData.SetMarker(ctl, None)
            bool good = false
            int tries = 0
            while spot && !good && tries < 4
                float angle = turn + p * 360.0 / (posts - 1) + tries * 50.0
                float wantX = area[0] + reach * Math.Sin(angle)
                float wantY = area[1] + reach * Math.Cos(angle)
                spot.SetPosition(wantX, wantY, at[2])
                DPLC:Ground.Settle(spot)
                good = DPLC:WorldData.FlatDistance(ctl, spot, wantX, wantY) <= snapMax
                ; not on top of another post (on a bridge they all snap to the same deck)
                int o = 0
                while good && o < spots.Length
                    good = spots[o].GetDistance(spot) >= postGap
                    o += 1
                endwhile
                tries += 1
            endwhile
            if spot && good
                camp.Add(spot)
                spots.Add(spot)
            elseif spot
                spot.Delete()
            endif
            p += 1
        endwhile
    endif
    PlaceCampPiece(ctl, anchor, 0x0016BD74, 0.0, 260.0, 0.0)     ; the flag (checkpoint "Small post")
    int s = 0
    while s < spots.Length
        PlaceCampPiece(ctl, spots[s], 0x00072A0C, 220.0, 0.0, 90.0)    ; sandbag walls
        PlaceCampPiece(ctl, spots[s], 0x00072A0C, -220.0, 0.0, 90.0)
        s += 1
    endwhile
    ; then the men already standing at the camp walk to their outposts' places
    int k = 0
    while spots.Length > 1 && k < heldMen.Length
        ObjectReference post = spots[k % spots.Length]
        if post != anchor && heldMen[k]
            float[] ps = DPLC:Plugin.RefSpot(post)
            float mx = ps[0] + Utility.RandomFloat(-400.0, 400.0)
            float my = ps[1] + Utility.RandomFloat(-400.0, 400.0)
            float mg = DPLC:Plugin.GroundAt(mx, my, ps[2])
            if mg > -999998.0 && Math.Abs(mg - ps[2]) <= 600.0
                heldMen[k].SetPosition(mx, my, mg)
                DPLC:Ground.OntoNavmesh(heldMen[k], mx, my, mg)
            else
                heldMen[k].MoveTo(post, mx - ps[0], my - ps[1], 0.0)
                DPLC:Ground.Settle(heldMen[k])
            endif
        endif
        k += 1
    endwhile
    ; Each post's men live round it (2026-11-22): one on watch facing out from the
    ; sector's middle where two or more are there, a bedroll for each of the others.
    float midX = at[0]
    float midY = at[1]
    if area.Length >= 3
        midX = area[0]
        midY = area[1]
    endif
    s = 0
    while s < spots.Length
        ObjectReference home = spots[s]
        Actor[] here = new Actor[0]
        k = s
        while k < heldMen.Length
            here.Add(heldMen[k])
            k += spots.Length
        endwhile
        ObjectReference[] watchPosts = new ObjectReference[0]
        float hx = home.GetPositionX()
        float hy = home.GetPositionY()
        if here.Length >= 2
            float outward = DPLC:Watch.HeadingOf(hx - midX, hy - midY)
            ObjectReference watchPost = DPLC:Watch.PlaceWatchPost(ctl, home, hx + 300.0 * Math.Sin(outward), hy + 300.0 * Math.Cos(outward), outward)
            if watchPost
                camp.Add(watchPost)
                watchPosts.Add(watchPost)
            endif
        endif
        int beds = here.Length - watchPosts.Length
        int b = 0
        while b < beds && b < 5
            PlaceCampPiece(ctl, home, ctl.BEDROLL_FORM, -320.0 + b * 160.0, -330.0, 0.0)
            b += 1
        endwhile
        DPLC:Watch.Settle(ctl, home, here, watchPosts)
        s += 1
    endwhile
    ; Captives at work (2026-11-12): up to four, at the game's own work furniture
    ; (hammering, sweeping), harmless and out of their faction.
    int working = DPLC:Plugin.CaptivesIn(aiZone) as int
    if working > 4
        working = 4
    endif
    ActorBase prisoner = DPLC:MoraleAndCrowd.EnemyBase(ctl, DPLC:Plugin.ZoneFaction(aiZone))
    int[] tools = new int[4]
    tools[0] = 0x000D96C7  ; NPCStandHammerHorizontal
    tools[1] = 0x000366B6  ; NPCPushBroomSweep
    tools[2] = 0x000D96C1  ; NPCKneelHammerVertical
    tools[3] = 0x000D96C9  ; NPCStandHammerVertical
    k = 0
    while prisoner && k < working
        Form tool = Game.GetFormFromFile(tools[k], "Fallout4.esm")
        ObjectReference spot = None
        if tool
            spot = anchor.PlaceAtMe(tool)
        endif
        Actor worker = anchor.PlaceActorAtMe(prisoner)
        if spot && worker
            spot.MoveTo(anchor, -450.0 + k * 300.0, -550.0, 0.0)
            DPLC:Ground.Settle(spot)
            camp.Add(spot)
            worker.RemoveFromAllFactions()
            worker.SetValue(Game.GetAggressionAV(), 0.0)
            worker.SetValue(Game.GetConfidenceAV(), 0.0)
            worker.StopCombat()
            worker.MoveTo(spot)
            worker.SnapIntoInteraction(spot)
            heldMen.Add(worker)
        elseif worker
            worker.Delete()
        endif
        k += 1
    endwhile
    DPLC:Plugin.NoteDiagnostic("Held sector shown: " + DPLC:Plugin.ZoneName(aiZone) + ", " + heldMen.Length + " men, " + working + " captives at work")
EndFunction

; The camp the DLL lays out from the place (camp.hpp): its middle on flat clear ground with
; cover toward the enemy, tents and bedrolls behind the fire, watch posts out on the high
; ground with sandbags, the flag where it is seen; each piece on the real ground, leaning
; with it, touching nothing. Men round the fire, then to their posts and beds (Watch).
bool Function ShowHeldCamp(DPLC:Controller ctl, int aiZone, float[] at, ObjectReference anchor, ObjectReference[] camp, Actor[] heldMen) global
    float[] plan = DPLC:Plugin.PlanHeldCamp(aiZone, at[0], at[1], at[2], ctl.HELD_MAX)
    DPLC:Plugin.PerfMark("HeldPlan")
    if plan.Length < 7 || plan[0] < 0.5
        return false
    endif
    int[] forms = DPLC:Plugin.HeldCampForms()
    int pieces = plan[5] as int
    anchor.SetPosition(plan[1], plan[2], plan[3])
    ctl.PHeldX = plan[1]
    ctl.PHeldY = plan[2]
    ObjectReference[] watchPosts = new ObjectReference[0]
    ObjectReference[] workSpots = new ObjectReference[0]
    PlacePlanned(anchor, forms, pieces, camp, watchPosts, workSpots, ctl.PCampLightsOn)
    DPLC:Plugin.PerfMark("HeldPieces")
    StringCampPowerWires(camp)
    DPLC:Plugin.PerfMark("HeldWires")
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    int men = Math.Ceiling(DPLC:Plugin.ZoneGarrison(aiZone))
    if men > ctl.HELD_MAX
        men = ctl.HELD_MAX
    endif
    float[] spots = new float[0]
    int m = 0
    while m < men
        DPLC:Ground.AddSpot(spots, plan[1] + Utility.RandomFloat(-300.0, 300.0), plan[2] + Utility.RandomFloat(-300.0, 300.0), plan[3], Utility.RandomFloat(0.0, 360.0))
        m += 1
    endwhile
    Actor[] placed = DPLC:Ground.SpawnMen(soldier, spots, anchor)
    m = 0
    while m < placed.Length
        heldMen.Add(placed[m])
        m += 1
    endwhile
    DPLC:Plugin.PerfMark("HeldMen")
    AssignNamedSoldiers(heldMen, aiZone, "", 0, 3)
    DPLC:Plugin.PerfMark("HeldNames")
    if heldMen.Length >= 4
        float[] roofs = DPLC:Plugin.RooftopWatchSpots(plan[1], plan[2], plan[3], plan[4], 1, 1400.0)
        if roofs && roofs.Length >= 3
            float rx = roofs[0]
            float ry = roofs[1]
            float rz = roofs[2]
            if DPLC:Plugin.HasLineOfSight3D(rx, ry, rz + 64.0, plan[1], plan[2], plan[3] + 64.0)
                ObjectReference roofPost = DPLC:Watch.PlaceWatchPost(ctl, anchor, rx, ry, plan[4], rz)
                if roofPost
                    if camp.Length < 128
                        camp.Add(roofPost)
                    endif
                    if watchPosts.Length < 128
                        watchPosts.Add(roofPost)
                    endif
                endif
            endif
        endif
    endif
    DPLC:Plugin.PerfMark("HeldRoof")
    DPLC:Watch.Settle(ctl, anchor, heldMen, watchPosts)
    DPLC:Plugin.PerfMark("HeldSettle")
    ; captives at work, one at each work spot the camp has
    ActorBase prisoner = DPLC:MoraleAndCrowd.EnemyBase(ctl, DPLC:Plugin.ZoneFaction(aiZone))
    int k = 0
    while prisoner && k < workSpots.Length
        Actor worker = anchor.PlaceActorAtMe(prisoner)
        if worker
            worker.RemoveFromAllFactions()
            worker.SetValue(Game.GetAggressionAV(), 0.0)
            worker.SetValue(Game.GetConfidenceAV(), 0.0)
            worker.StopCombat()
            worker.MoveTo(workSpots[k])
            worker.SnapIntoInteraction(workSpots[k])
            heldMen.Add(worker)
        endif
        k += 1
    endwhile
    DPLC:Plugin.NoteDiagnostic("Held camp shown: " + DPLC:Plugin.ZoneName(aiZone) + ", " + camp.Length + " pieces, " + men + " men, " + workSpots.Length + " captives, " + watchPosts.Length + " watch posts")
    return true
EndFunction

; The last camp the DLL planned (PlanHeldCamp / PlanRearCamp): each piece at its spot, height
; and lean; watch posts (role 5) and work spots (role 7) handed back. The arrays start empty,
; and an empty array reads as false and also equals None in Papyrus: test only their Length,
; or nothing is ever added (seen 2026-11-28: "Held camp shown: 0 pieces" with the camp
; standing, untracked and never deleted). Callers always pass arrays.
Function PlacePlanned(ObjectReference akAnchor, int[] aiForms, int aiPieces, ObjectReference[] akCamp, ObjectReference[] akWatch, ObjectReference[] akWork, bool abLightsOn = true) global
    int[] spawned = DPLC:Plugin.SpawnHeldCampBatch(abLightsOn)
    if spawned && spawned.Length > 0
        int lim = spawned.Length
        if aiPieces < lim
            lim = aiPieces
        endif
        int okCount = 0
        int s = 0
        while s < lim
            if spawned[s] != 0
                okCount += 1
            endif
            s += 1
        endwhile
        if okCount > 0
            int b = 0
            while b < lim
                if spawned[b] != 0
                    ObjectReference piece = Game.GetForm(spawned[b]) as ObjectReference
                    if piece
                        if akCamp.Length < 128
                            akCamp.Add(piece)
                        endif
                        float[] p = DPLC:Plugin.HeldCampPiece(b)
                        if p && p.Length >= 1
                            int role = p[0] as int
                            if role == 5
                                if akWatch.Length < 128
                                    akWatch.Add(piece)
                                endif
                            elseif role == 7
                                if akWork.Length < 128
                                    akWork.Add(piece)
                                endif
                            endif
                        endif
                    endif
                endif
                b += 1
            endwhile
            return
        endif
    endif
    int i = 0
    while i < aiPieces && aiForms && i < aiForms.Length
        float[] p = DPLC:Plugin.HeldCampPiece(i)
        Form base = Game.GetFormFromFile(aiForms[i], "Fallout4.esm")
        if p && p.Length >= 7 && base
            ; placed out of sight, then set where planned and shown
            ObjectReference piece = akAnchor.PlaceAtMe(base, 1, false, true, true)
            if piece
                DPLC:Plugin.PlaceRefTransform(piece, p[1], p[2], p[3], p[5], p[6], p[4])
                if abLightsOn || !DPLC:Plugin.IsCampLightForm(aiForms[i])
                    piece.EnableNoWait()
                endif
                if akCamp.Length < 128
                    akCamp.Add(piece)
                endif
                int role = p[0] as int
                if role == 5
                    if akWatch.Length < 128
                        akWatch.Add(piece)
                    endif
                elseif role == 7
                    if akWork.Length < 128
                        akWork.Add(piece)
                    endif
                endif
            endif
        endif
        i += 1
    endwhile
EndFunction

Function PlaceCampPiece(DPLC:Controller ctl, ObjectReference akAt, int aiForm, float afX, float afY, float afRot) global
    Form base = Game.GetFormFromFile(aiForm, "Fallout4.esm")
    if !base || !akAt
        return
    endif
    ; Only on ground the data knows, near the post's own height (seen 2026-11-11 and again
    ; 2026-11-27: sandbags floating on the water at the Riptide; 2026-11-13: in mid-air on
    ; its deck, and stacked across a bridge after a snap): where it is not known (water, off
    ; the data) the piece is left out. The ground comes from the data, so a piece costs four
    ; frames' waits, not a dozen (a simple camp took 6.7 s at the Riptide).
    float[] post = DPLC:Plugin.RefSpot(akAt)
    if post.Length < 3
        return
    endif
    float x = post[0] + afX
    float y = post[1] + afY
    float g = DPLC:Plugin.GroundAt(x, y, post[2])
    if g < -999998.0 || Math.Abs(g - post[2]) > 150.0
        return
    endif
    ObjectReference piece = akAt.PlaceAtMe(base, 1, false, true)  ; out of sight until set
    if piece
        DPLC:Plugin.PlaceRefTransform(piece, x, y, g, 0.0, 0.0, afRot)
        piece.EnableNoWait()
        ctl.PHeldCamp.Add(piece)
    endif
EndFunction

Function HideHeld(DPLC:Controller ctl) global
    int dead = DPLC:MoraleAndCrowd.DeadIn(ctl, ctl.PHeldMen)  ; killed while the camp stood: the garrison loses them
    if dead > 0 && ctl.PHeldShown >= 0
        DPLC:Plugin.MenKilled(ctl.PHeldX, ctl.PHeldY, dead as float)
    endif
    int k = 0
    while ctl.PHeldMen && k < ctl.PHeldMen.Length
        if ctl.PHeldMen[k]
            if !ctl.PHeldMen[k].IsDead()
                DPLC:Plugin.UnregisterSoldier3D(ctl.PHeldMen[k])
            endif
            DPLC:MoraleAndCrowd.Sandbox(ctl, ctl.PHeldMen[k], false)  ; out of the collection, or it stays in the save
            ctl.PHeldMen[k].DisableNoWait()
            ctl.PHeldMen[k].Delete()
        endif
        k += 1
    endwhile
    k = 0
    while ctl.PHeldCamp && k < ctl.PHeldCamp.Length
        if ctl.PHeldCamp[k]
            ctl.PHeldCamp[k].DisableNoWait()
            ctl.PHeldCamp[k].Delete()
        endif
        k += 1
    endwhile
    ctl.PHeldMen = new Actor[0]
    ctl.PHeldCamp = new ObjectReference[0]
    ctl.PHeldShown = -1
    DPLC:Watch.Prune(ctl)
EndFunction

Function CheckRearCamps(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    bool outdoors = ctl.PTickOutdoors
    if ctl.PCampNode != ""
        if !outdoors || !ctl.PCampAnchor || DPLC:WorldData.PlayerDist(ctl, ctl.PCampX, ctl.PCampY) > ctl.CAMP_HIDE
            HideCamp(ctl)
        endif
        return
    endif
    if !outdoors || ctl.PBattle3DId != 0
        return
    endif
    string[] sites = DPLC:Plugin.RearCampSites()
    bool enemy = false
    int i = 0
    while i < sites.Length
        if sites[i] == "|"
            enemy = true
        else
            float[] at = DPLC:Plugin.NodePosition(sites[i])
            if at.Length >= 3 && DPLC:WorldData.PlayerDist(ctl, at[0], at[1]) <= ctl.CAMP_SHOW
                ShowCamp(ctl, sites[i], at, enemy)
                return
            endif
        endif
        i += 1
    endwhile
EndFunction

Function ShowCamp(DPLC:Controller ctl, string asNode, float[] afAt, bool abEnemy) global
    DPLC:Plugin.NoteDiagnostic("Rear camp placing at " + asNode)
    ctl.PCampAnchor = DPLC:WorldData.SetMarker(ctl, ctl.PCampAnchor)
    if !ctl.PCampAnchor
        return
    endif
    ctl.PCampNode = asNode
    ctl.PCampPieces = new ObjectReference[0]
    ctl.PCampMen = new Actor[0]
    ; laid out from the place by the DLL (2026-11-24): a tent over the bedrolls, a watch post,
    ; sandbags, a crate, the fire, our flag only on ours; the old fixed layout without a plan
    float[] plan = DPLC:Plugin.PlanRearCamp(asNode, abEnemy)
    if plan.Length >= 7 && plan[0] > 0.5
        ctl.PCampX = plan[1]
        ctl.PCampY = plan[2]
        ctl.PCampAnchor.SetPosition(plan[1], plan[2], plan[3])
        ObjectReference[] posts = new ObjectReference[0]
        ObjectReference[] work = new ObjectReference[0]
        ObjectReference[] laid = ctl.PCampPieces
        PlacePlanned(ctl.PCampAnchor, DPLC:Plugin.HeldCampForms(), plan[5] as int, laid, posts, work, ctl.PCampLightsOn)
        Actor[] men = ctl.PCampMen
        if abEnemy
            Actor[] guards = DPLC:MoraleAndCrowd.SpawnGroup(ctl, ctl.PCampAnchor, "gunners", 2, 300.0, 150.0, 500.0, None, 2)
            DPLC:Battle3D.AddAll(ctl, men, guards)
        else
            ActorBase ours = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
            int m = 0
            while ours && m < 2
                Actor man = ctl.PCampAnchor.PlaceActorAtMe(ours)
                if man
                    man.MoveTo(ctl.PCampAnchor, Utility.RandomFloat(-250.0, 250.0), Utility.RandomFloat(-250.0, 250.0), 0.0)
                    DPLC:Ground.Settle(man)
                    men.Add(man)
                endif
                m += 1
            endwhile
            AssignNamedSoldiers(men, -1, asNode, 0, 1)
        endif
        DPLC:Watch.Settle(ctl, ctl.PCampAnchor, men, posts)
        DPLC:Plugin.NoteDiagnostic("Rear camp shown at " + asNode + ", enemy " + abEnemy + ", " + laid.Length + " pieces (planned)")
        return
    endif
    ; a little off the crossroads, to the side of the road
    ctl.PCampX = afAt[0] + 700.0
    ctl.PCampY = afAt[1] + 300.0
    ctl.PCampAnchor.SetPosition(ctl.PCampX, ctl.PCampY, afAt[2])
    DPLC:Ground.Settle(ctl.PCampAnchor)
    PlaceCampAt(ctl, 0x00064130, 0.0, 0.0, 90.0)       ; tent (checkpoint "Bunker")
    PlaceCampAt(ctl, 0x00064130, 450.0, 0.0, 90.0)
    PlaceCampAt(ctl, 0x00072A0C, 0.0, -350.0, 0.0)     ; sandbags
    PlaceCampAt(ctl, 0x00072A0C, 450.0, -350.0, 0.0)
    if abEnemy
        PlaceCampAt(ctl, 0x00001E02, 220.0, 380.0, 0.0)  ; a barricade, no Minutemen flag
        Actor[] guards = DPLC:MoraleAndCrowd.SpawnGroup(ctl, ctl.PCampAnchor, "gunners", 2, 360.0, 150.0, 500.0, None, 2)
        DPLC:Battle3D.AddAll(ctl, ctl.PCampMen, guards)
    else
        PlaceCampAt(ctl, 0x0016BD74, 220.0, 380.0, 0.0)  ; our flag
        ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
        int k = 0
        while soldier && k < 2
            Actor man = ctl.PCampAnchor.PlaceActorAtMe(soldier)
            if man
                man.MoveTo(ctl.PCampAnchor, Utility.RandomFloat(-300.0, 300.0), Utility.RandomFloat(-300.0, 300.0), 0.0)
                DPLC:Ground.Settle(man)
                ctl.PCampMen.Add(man)
            endif
            k += 1
        endwhile
        AssignNamedSoldiers(ctl.PCampMen, -1, asNode, 0, 1)
    endif
    ; They live at the camp, ours or theirs (2026-11-22): one on watch facing the
    ; crossroads (the camp stands 700, 300 off it), a bedroll by the tents for the other.
    ObjectReference[] watchPosts = new ObjectReference[0]
    ObjectReference watchPost = DPLC:Watch.PlaceWatchPost(ctl, ctl.PCampAnchor, ctl.PCampX - 250.0, ctl.PCampY - 150.0, DPLC:Watch.HeadingOf(-700.0, -300.0))
    if watchPost
        ctl.PCampPieces.Add(watchPost)
        watchPosts.Add(watchPost)
    endif
    PlaceCampAt(ctl, ctl.BEDROLL_FORM, 225.0, -60.0, 0.0)
    PlaceCampAt(ctl, ctl.BEDROLL_FORM, 225.0, 120.0, 0.0)
    DPLC:Watch.Settle(ctl, ctl.PCampAnchor, ctl.PCampMen, watchPosts)
    DPLC:Plugin.NoteDiagnostic("Rear camp shown at " + asNode + ", enemy " + abEnemy)
EndFunction

Function PlaceCampAt(DPLC:Controller ctl, int aiForm, float afX, float afY, float afRot) global
    Form base = Game.GetFormFromFile(aiForm, "Fallout4.esm")
    if !base || !ctl.PCampAnchor
        return
    endif
    ObjectReference piece = ctl.PCampAnchor.PlaceAtMe(base)
    if piece
        piece.MoveTo(ctl.PCampAnchor, afX, afY, 0.0)
        DPLC:Ground.Settle(piece, false)  ; on the ground, never on water
        piece.SetAngle(0.0, 0.0, afRot)
        ctl.PCampPieces.Add(piece)
    endif
EndFunction

Function HideCamp(DPLC:Controller ctl) global
    int k = 0
    while ctl.PCampPieces && k < ctl.PCampPieces.Length
        if ctl.PCampPieces[k]
            ctl.PCampPieces[k].DisableNoWait()
            ctl.PCampPieces[k].Delete()
        endif
        k += 1
    endwhile
    k = 0
    while ctl.PCampMen && k < ctl.PCampMen.Length
        DPLC:Battle3D.KeepOrDelete(ctl, ctl.PCampMen[k], true)
        k += 1
    endwhile
    ctl.PCampPieces = new ObjectReference[0]
    ctl.PCampMen = new Actor[0]
    ctl.PCampNode = ""
    DPLC:Watch.Prune(ctl)
EndFunction

Function CheckPlaces(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    bool outdoors = ctl.PTickOutdoors
    if ctl.PPlaceShown != ""
        float[] info = DPLC:Plugin.SiteInfo(ctl.PPlaceShown)
        bool gone = !outdoors || info.Length < 6 || DPLC:WorldData.PlayerDist(ctl, info[0], info[1]) > ctl.PLACE_HIDE
        if gone || (info[4] as int) != ctl.PPlaceStageShown || (info[5] as int) != ctl.PPlaceOwnerShown
            HidePlace(ctl)
        endif
        return
    endif
    if !outdoors || ctl.PBattle3DId != 0
        return
    endif
    string[] near = DPLC:Plugin.SitesNear(ctl.PTickX, ctl.PTickY, ctl.PLACE_SHOW)
    int i = 0
    while i < near.Length
        DPLC:Plugin.RevealSite(near[i])
        float[] info = DPLC:Plugin.SiteInfo(near[i])
        if info.Length >= 6 && info[3] >= 1.0 && info[4] >= 1.0 && info[5] >= 1.0
            ShowPlace(ctl, near[i], info)
            return
        endif
        i += 1
    endwhile
EndFunction

Function ShowPlace(DPLC:Controller ctl, string asSite, float[] afInfo) global
    ctl.PPlaceAnchor = DPLC:WorldData.SetMarker(ctl, ctl.PPlaceAnchor)
    if !ctl.PPlaceAnchor
        return
    endif
    ctl.PPlaceAnchor.SetPosition(afInfo[0], afInfo[1], afInfo[2])
    DPLC:Ground.Settle(ctl.PPlaceAnchor)
    ctl.PPlaceShown = asSite
    ctl.PPlaceStageShown = afInfo[4] as int
    ctl.PPlaceOwnerShown = afInfo[5] as int
    ctl.PPlacePieces = new ObjectReference[0]
    ctl.PPlaceMen = new Actor[0]
    int role = afInfo[3] as int
    int stage = ctl.PPlaceStageShown
    bool ours = ctl.PPlaceOwnerShown == 1
    float[] own = DPLC:Plugin.SitePieces(asSite)
    int[] pieceForms = DPLC:Plugin.SitePieceForms(asSite)
    if own.Length >= 4
        int k = 0
        int pf = 0
        while k + 3 < own.Length && pf < pieceForms.Length
            PlacePiece(ctl, pieceForms[pf], own[k + 1], own[k + 2], own[k + 3])
            k += 4
            pf += 1
        endwhile
    elseif ours
        LayOutOurs(ctl, role, stage)
    else
        LayOutTheirs(ctl, DPLC:Plugin.SiteOwner(asSite), stage)
    endif
    if ours
        PeopleOurs(ctl, role, stage)
    else
        Actor[] guards = DPLC:MoraleAndCrowd.SpawnGroup(ctl, ctl.PPlaceAnchor, DPLC:Plugin.SiteOwner(asSite), Min(ctl, stage * 2, ctl.PLACE_MEN_MAX), 360.0, 300.0, 900.0, None, 2)
        DPLC:Battle3D.AddAll(ctl, ctl.PPlaceMen, guards)
    endif
    DPLC:Plugin.NoteDiagnostic("Site shown: " + asSite + ", role " + role + ", stage " + stage + ", ours " + ours + ", " + ctl.PPlacePieces.Length + " pieces, " + ctl.PPlaceMen.Length + " people")
EndFunction

int Function Min(DPLC:Controller ctl, int a, int b) global
    if a < b
        return a
    endif
    return b
EndFunction

Function PlaceRing(DPLC:Controller ctl, int aiForm, int aiCount, float afDist, float afFrom) global
    int k = 0
    while k < aiCount
        float angle = afFrom + k * (360.0 / aiCount)
        PlacePiece(ctl, aiForm, afDist * Math.Sin(angle), afDist * Math.Cos(angle), angle)
        k += 1
    endwhile
EndFunction

Function LayOutOurs(DPLC:Controller ctl, int aiRole, int aiStage) global
    PlacePiece(ctl, 0x0016BD74, 0.0, 300.0, 0.0)  ; our flag
    if aiRole == ctl.ROLE_TOWN
        PlacePiece(ctl, 0x00060D53, 0.0, 0.0, 0.0)    ; campfire
        PlacePiece(ctl, 0x001DA027, 0.0, 0.0, 0.0)    ; its fire
        PlaceRing(ctl, 0x00064130, aiStage + 1, 650.0, 30.0)  ; tents
        if aiStage >= 2
            PlaceRing(ctl, 0x002039EC, aiStage, 900.0, 0.0)   ; more shelters
        endif
    elseif aiRole == ctl.ROLE_BASE
        PlaceRing(ctl, 0x00064130, aiStage * 2, 700.0, 0.0)   ; rows of tents
        PlaceRing(ctl, 0x00072A0C, 2 + aiStage, 1000.0, 45.0)  ; sandbag walls
        PlaceRing(ctl, 0x0008665B, aiStage, 450.0, 90.0)      ; cots
    elseif aiRole == ctl.ROLE_HOSPITAL
        PlaceRing(ctl, 0x00064130, aiStage, 600.0, 0.0)
        PlaceRing(ctl, 0x0008665B, aiStage * 2, 350.0, 15.0)  ; cots for the wounded
    elseif aiRole == ctl.ROLE_FOUNDRY
        PlaceRing(ctl, 0x001DA026, aiStage, 500.0, 0.0)       ; fires and smoke
        PlaceRing(ctl, 0x002039FD, aiStage, 800.0, 60.0)      ; work tents
    elseif aiRole == ctl.ROLE_FACTORY || aiRole == ctl.ROLE_DEPOT
        PlaceRing(ctl, 0x00203A0B, aiStage, 600.0, 0.0)       ; covered stores
        PlaceRing(ctl, 0x00072A0C, aiStage, 900.0, 30.0)
    elseif aiRole == ctl.ROLE_WATCH
        PlaceRing(ctl, 0x00072A0C, 3 + aiStage, 400.0, 0.0)   ; a sandbag ring
    endif
EndFunction

Function LayOutTheirs(DPLC:Controller ctl, string asFaction, int aiStage) global
    PlaceRing(ctl, 0x00001E02, 2 + aiStage, 800.0, 0.0)  ; barricades
    if asFaction == "raiders" || asFaction == "forged"
        PlaceRing(ctl, 0x002039EC, aiStage + 1, 550.0, 20.0)  ; raider shelters
    else
        PlaceRing(ctl, 0x00064130, aiStage + 1, 550.0, 20.0)
    endif
EndFunction

Function PeopleOurs(DPLC:Controller ctl, int aiRole, int aiStage) global
    int soldiers = 1
    int settlers = 0
    if aiRole == ctl.ROLE_TOWN
        settlers = aiStage * 2
    elseif aiRole == ctl.ROLE_BASE
        soldiers = aiStage * 3
    elseif aiRole == ctl.ROLE_HOSPITAL
        settlers = aiStage
    elseif aiRole == ctl.ROLE_FACTORY || aiRole == ctl.ROLE_FOUNDRY || aiRole == ctl.ROLE_DEPOT
        settlers = aiStage * 2
    elseif aiRole == ctl.ROLE_WATCH
        soldiers = aiStage
    endif
    soldiers = Min(ctl, soldiers, ctl.PLACE_MEN_MAX)
    settlers = Min(ctl, settlers, ctl.PLACE_MEN_MAX - soldiers)
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    int k = 0
    while soldier && k < soldiers
        PlacePerson(ctl, soldier)
        k += 1
    endwhile
    int[] folk = new int[6]  ; settlers without workshop scripts (EncWorkshopNPC...b)
    folk[0] = 0x0024A022
    folk[1] = 0x0024A015
    folk[2] = 0x0024A023
    folk[3] = 0x0024A016
    folk[4] = 0x0024A024
    folk[5] = 0x0024A017
    k = 0
    while k < settlers
        ActorBase who = Game.GetFormFromFile(folk[Utility.RandomInt(0, 5)], "Fallout4.esm") as ActorBase
        if who
            PlacePerson(ctl, who)
        endif
        k += 1
    endwhile
EndFunction

Function PlacePerson(DPLC:Controller ctl, ActorBase akBase) global
    Actor a = ctl.PPlaceAnchor.PlaceActorAtMe(akBase)
    if a
        a.MoveTo(ctl.PPlaceAnchor, Utility.RandomFloat(-600.0, 600.0), Utility.RandomFloat(-600.0, 600.0), 0.0)
        DPLC:Ground.Settle(a)
        ctl.PPlaceMen.Add(a)
    endif
EndFunction

Function PlacePiece(DPLC:Controller ctl, int aiForm, float afX, float afY, float afRot) global
    Form base = Game.GetFormFromFile(aiForm, "Fallout4.esm")
    if !base || !ctl.PPlaceAnchor
        return
    endif
    ObjectReference piece = ctl.PPlaceAnchor.PlaceAtMe(base)
    if piece
        piece.MoveTo(ctl.PPlaceAnchor, afX, afY, 0.0)
        DPLC:Ground.Settle(piece, false)  ; on the ground, never on water
        piece.SetAngle(0.0, 0.0, afRot)
        if !ctl.PCampLightsOn && DPLC:Plugin.IsCampLightForm(aiForm)
            piece.DisableNoWait()
        endif
        ctl.PPlacePieces.Add(piece)
    endif
EndFunction

Function HidePlace(DPLC:Controller ctl) global
    int k = 0
    while ctl.PPlacePieces && k < ctl.PPlacePieces.Length
        if ctl.PPlacePieces[k]
            ctl.PPlacePieces[k].Disable()
            ctl.PPlacePieces[k].Delete()
        endif
        k += 1
    endwhile
    k = 0
    while ctl.PPlaceMen && k < ctl.PPlaceMen.Length
        DPLC:Battle3D.KeepOrDelete(ctl, ctl.PPlaceMen[k], true)
        k += 1
    endwhile
    ctl.PPlacePieces = new ObjectReference[0]
    ctl.PPlaceMen = new Actor[0]
    ctl.PPlaceShown = ""
EndFunction

; Sectors with one of our agents there: on a mission now, or staying with a leader he
; found (until that leader dies).
string[] Function AgentZones(DPLC:Controller ctl) global
    string[] zones = DPLC:Plugin.SpyZonesNow()
    int[] leaderZones = ctl.PLeaderZones
    string[] agents = ctl.PLeaderAgents
    int k = 0
    while leaderZones && k < leaderZones.Length
        string id = DPLC:Plugin.ZoneId(leaderZones[k])
        bool someone = agents && k < agents.Length && agents[k] != ""  ; his cover not blown
        if someone && id != "" && zones.Find(id) < 0
            zones.Add(id)
        endif
        k += 1
    endwhile
    return zones
EndFunction

; ---------------------------------------------------------------- agents' bodies, kept

Actor Function StashedBody(DPLC:Controller ctl, string asName) global
    if asName == "" || !ctl.PAgentBodyNames || !ctl.PAgentBodies
        return None
    endif
    int at = ctl.PAgentBodyNames.Find(asName)
    if at < 0 || at >= ctl.PAgentBodies.Length
        return None
    endif
    Actor body = ctl.PAgentBodies[at]
    if !body || body.IsDeleted() || body.IsDead()
        return None
    endif
    return body
EndFunction

Function StashBody(DPLC:Controller ctl, Actor akBody, string asName) global
    if !akBody || asName == ""
        return
    endif
    if !ctl.PAgentBodies || !ctl.PAgentBodyNames || ctl.PAgentBodies.Length != ctl.PAgentBodyNames.Length
        ctl.PAgentBodies = new Actor[0]
        ctl.PAgentBodyNames = new string[0]
    endif
    int at = ctl.PAgentBodyNames.Find(asName)
    if at >= 0
        ctl.PAgentBodies[at] = akBody
    else
        ctl.PAgentBodies.Add(akBody)
        ctl.PAgentBodyNames.Add(asName)
    endif
EndFunction

; Detach from the stash without deleting (used when the agent joins a 3D battle on our side).
Function DetachBody(DPLC:Controller ctl, Actor akBody) global
    if !akBody || !ctl.PAgentBodies
        return
    endif
    int at = ctl.PAgentBodies.Find(akBody)
    if at >= 0
        ctl.PAgentBodies.Remove(at)
        if ctl.PAgentBodyNames && at < ctl.PAgentBodyNames.Length
            ctl.PAgentBodyNames.Remove(at)
        endif
    endif
EndFunction

Function ApplyAgentName(Actor akAgent, string asAgentName) global
    if !akAgent || asAgentName == ""
        return
    endif
    ActorBase own = akAgent.GetLeveledActorBase()
    int ownId = 0
    if own
        ownId = own.GetFormID()
    endif
    string full = DPLC:Plugin.FormatAgentName(asAgentName, akAgent.GetDisplayName())
    if full == ""
        return
    endif
    if own && ownId >= -16777216 && ownId < 0
        own.SetName(full)
    endif
    ; on the reference too: a body made from the faction's face NPC shares its base with
    ; every Gunner made from it, so only his own reference may carry his name
    DPLC:Plugin.SetAgentDisplayName(akAgent, full)
EndFunction

; His place: the wait spot he is linked to (PAgentMoveGoal). DPLC_AgentLive on the AgentBody
; alias (CK part V) keeps him round it, sitting, leaning, keeping watch.
Function SettleAgent(DPLC:Controller ctl, Actor akAgent, float afX, float afY, float afZ) global
    if !akAgent
        return
    endif
    ctl.PAgentMoveGoal = DPLC:WorldData.SetMarker(ctl, ctl.PAgentMoveGoal)
    if ctl.PAgentMoveGoal
        ctl.PAgentMoveGoal.SetPosition(afX, afY, afZ)
        DPLC:Ground.Settle(ctl.PAgentMoveGoal)
        DPLC:Plugin.SetLinkedRefNative(akAgent, ctl.PAgentMoveGoal)
    endif
    akAgent.EvaluatePackage()
EndFunction

; The agent in the AgentBody alias (his package) and his marker (objective 60), shown only
; while the Agents tab's marker switch is on. None clears both: his body put away, revealed,
; dead, or on boot.
Function AgentMarker(DPLC:Controller ctl, Actor akAgent) global
    ReferenceAlias body = ctl.GetAlias(ctl.AGENT_BODY_ALIAS) as ReferenceAlias
    if !body
        return
    endif
    if akAgent && !akAgent.IsDead()
        body.ForceRefTo(akAgent)
        ctl.SetObjectiveDisplayed(ctl.AGENT_OBJECTIVE, ctl.PAgentMarkerOn)
    else
        ctl.SetObjectiveDisplayed(ctl.AGENT_OBJECTIVE, false)
        body.Clear()
    endif
EndFunction

; The Agents tab's switch: the marker on our agent out there now follows it at once.
Function SetAgentMarkerOn(DPLC:Controller ctl, bool abOn) global
    ctl.PAgentMarkerOn = abOn
    Actor agent = ctl.PAgentActor
    if agent && !agent.IsDead() && !agent.IsDisabled()
        ctl.SetObjectiveDisplayed(ctl.AGENT_OBJECTIVE, abOn)
    endif
EndFunction

; Gone for good (dead, or his work there over): deleted, out of the list.
Function DropBody(DPLC:Controller ctl, Actor akBody) global
    if akBody
        DPLC:Plugin.UnregisterAgent3D(akBody)
    endif
    DetachBody(ctl, akBody)
    if akBody && !akBody.IsDeleted()
        DPLC:Battle3D.KeepOrDelete(ctl, akBody, true)
    endif
EndFunction

; Bodies of agents no longer out in any sector (home, fallen, caught) are deleted.
Function PruneBodies(DPLC:Controller ctl, string[] asZones) global
    if !ctl.PAgentBodyNames || ctl.PAgentBodyNames.Length == 0
        return
    endif
    string[] out = new string[0]
    int z = 0
    while z < asZones.Length
        out.Add(DPLC:Agents.AgentNameIn(ctl, asZones[z]))
        z += 1
    endwhile
    int k = ctl.PAgentBodyNames.Length - 1
    while k >= 0
        if out.Find(ctl.PAgentBodyNames[k]) < 0 || !ctl.PAgentBodies || k >= ctl.PAgentBodies.Length || !ctl.PAgentBodies[k] || ctl.PAgentBodies[k].IsDeleted() || ctl.PAgentBodies[k].IsDead()
            Actor body = None
            if ctl.PAgentBodies && k < ctl.PAgentBodies.Length
                body = ctl.PAgentBodies[k]
                ctl.PAgentBodies.Remove(k)
            endif
            ctl.PAgentBodyNames.Remove(k)
            if body && !body.IsDeleted()
                DPLC:Plugin.UnregisterAgent3D(body)
                DPLC:Battle3D.KeepOrDelete(ctl, body, true)
            endif
        endif
        k -= 1
    endwhile
EndFunction

Function CheckDisguisedAgent(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    if ctl.PAgentActor
        Actor agent = ctl.PAgentActor
        if agent.IsDeleted()
            AgentMarker(ctl, None)
            DropBody(ctl, agent)
            ctl.PAgentActor = None
            ctl.PAgentZone = ""
            ctl.PAgentTold = false
            return
        endif
        float dist = player.GetDistance(agent)
        if agent.IsDead()
            ; killed while in disguise (not for show): the named soldier is dead
            string fallen = DPLC:Agents.AgentNameIn(ctl, ctl.PAgentZone)
            if fallen != "" && DPLC:Plugin.AgentFell(fallen)
                Debug.Notification("Agent " + fallen + " has fallen.")
            endif
            DPLC:Agents.ForgetAgentOf(ctl, ctl.PAgentZone)
        endif
        bool done = agent.IsDead() || AgentZones(ctl).Find(ctl.PAgentZone) < 0
        if done || dist > ctl.AGENT_HIDE
            AgentMarker(ctl, None)
            if done
                DropBody(ctl, agent)  ; dead, or his work there is over: gone for good
            else
                DPLC:Plugin.UnregisterAgent3D(agent)
                agent.Disable()  ; the player went away: kept for next time (same person, same face)
            endif
            ctl.PAgentActor = None
            ctl.PAgentZone = ""
            ctl.PAgentTold = false
        elseif dist <= ctl.AGENT_TALK
            if !ctl.PAgentTold
                ctl.PAgentTold = true
                DPLC:Agents.AgentSpeaks(ctl, agent, DPLC:Plugin.FindZone(ctl.PAgentZone))
            endif
        else
            if dist > ctl.AGENT_TALK * 3.0
                ctl.PAgentTold = false  ; he speaks again when the player comes back
            endif
            ; He stays at his place (DPLC_AgentLive keeps him round the spot he is linked to,
            ; sitting, leaning, keeping watch) and moves only for a reason. Agreed 2026-11-27:
            ; the old move to a new hiding spot every 35-55 s looked wrong and walked him into
            ; their ground.
            float now = Utility.GetCurrentRealTime()
            if !agent.IsInCombat() && player.IsInCombat() && dist <= ctl.AGENT_HIDE * 0.6 && now >= ctl.PAgentNextMoveAt
                ; a fight near him: he slips away from it, keeping low, and waits there
                ctl.PAgentNextMoveAt = now + 60.0
                float awayX = agent.GetPositionX() - ctl.PTickX
                float awayY = agent.GetPositionY() - ctl.PTickY
                float len = Math.Sqrt(awayX * awayX + awayY * awayY)
                if len < 1.0
                    len = 1.0
                endif
                SettleAgent(ctl, agent, agent.GetPositionX() + awayX / len * 900.0, agent.GetPositionY() + awayY / len * 900.0, agent.GetPositionZ())
                if !agent.IsSneaking()
                    agent.StartSneaking()
                endif
            elseif !ctl.PAgentTold && dist <= ctl.AGENT_TALK * 2.5 && !agent.IsInCombat()
                ; the player comes near: he gets up and walks over to report
                if agent.IsSneaking()
                    agent.StartSneaking()
                endif
                Var[] moveArgs = new Var[2]
                moveArgs[0] = player
                moveArgs[1] = 0.5
                agent.CallFunctionNoWait("PathToReference", moveArgs)
            endif
        endif
        return
    endif
    string[] zones = AgentZones(ctl)
    PruneBodies(ctl, zones)
    int i = 0
    while i < zones.Length
        bool revealedHere = ctl.PBattle3DId > 0 && ctl.PAgentRevealed != None && DPLC:Plugin.BattleZoneId(ctl.PBattle3DId) == zones[i]
        int zone = DPLC:Plugin.FindZone(zones[i])
        float[] at = DPLC:HolotapeUI.ZoneTargetPoint(ctl, zone)
        float near = 0.0
        if at.Length >= 3
            near = DPLC:WorldData.PlayerDist(ctl, at[0], at[1])
        endif
        if !revealedHere && at.Length >= 3 && near <= ctl.AGENT_SHOW && (StashedBody(ctl, DPLC:Agents.AgentNameIn(ctl, zones[i])) || Utility.GetCurrentRealTime() >= ctl.PAgentSpawnAfter)
            ctl.PDistantCursor = DPLC:WorldData.SetMarker(ctl, ctl.PDistantCursor)
            if ctl.PDistantCursor
                ; Outside their place, on the player's side of it, clear of the ground their
                ; people hold outdoors (seen 2026-11-22: he stood in the middle of Quincy's
                ; camp, then still among them at 1700). Set down there itself, so his own
                ; package keeps him there, not back in their camp.
                float maxOut = near + 2000.0
                if maxOut > ctl.AGENT_HIDE
                    maxOut = ctl.AGENT_HIDE
                endif
                float[] wait = DPLC:Plugin.AgentWaitPoint(zone, at[0], at[1], ctl.PTickX, ctl.PTickY, ctl.AGENT_OUT, maxOut)
                if wait.Length < 2
                    float toward = DPLC:Watch.HeadingOf(ctl.PTickX - at[0], ctl.PTickY - at[1])
                    wait = new float[2]
                    wait[0] = at[0] + ctl.AGENT_OUT * Math.Sin(toward)
                    wait[1] = at[1] + ctl.AGENT_OUT * Math.Cos(toward)
                endif
                ctl.PDistantCursor.SetPosition(wait[0], wait[1], at[2])
                DPLC:Ground.Settle(ctl.PDistantCursor)
                ; The same body as last time if he has one (same face), else a new one of
                ; the agent's own sex: a woman's name, one of their women, never the other
                ; (seen 2026-11-22: a man for a woman's name after 8 tries kept the last).
                ; Agents only go among people (no super mutants or synths).
                string agentFor = DPLC:Agents.AgentNameIn(ctl, zones[i])
                Actor kept = StashedBody(ctl, agentFor)
                if kept && kept == ctl.PAgentRevealed
                    return
                endif
                if kept && DPLC:Plugin.IsLegendaryName(kept.GetDisplayName())
                    DropBody(ctl, kept)
                    kept = None
                endif
                if kept
                    kept.MoveTo(ctl.PDistantCursor)
                    kept.Enable()
                    ApplyAgentName(kept, agentFor)
                    kept.StopCombat()
                    if kept.IsSneaking()
                        kept.StartSneaking()  ; he waits standing, like one of them
                    endif
                    kept.IgnoreFriendlyHits(true)
                    DPLC:Plugin.RegisterAgent3D(kept, agentFor, zones[i])
                    ctl.PAgentActor = kept
                    ctl.PAgentZone = zones[i]
                    ctl.PAgentTold = false
                    ctl.PAgentNextMoveAt = Utility.GetCurrentRealTime() + 40.0
                    SettleAgent(ctl, kept, wait[0], wait[1], at[2])
                    AgentMarker(ctl, kept)
                    Debug.Notification("Our agent waits near here.")
                    return
                endif
                int wantSex = 0
                if agentFor != "" && DPLC:Plugin.NameIsFemale(agentFor)
                    wantSex = 1
                endif
                ; His faction's own NPC of his sex, the face picked by his name: right the
                ; first time, the same face every visit (Fallout4.esm encGunnerFace*). The
                ; levelled list below only for a faction without such NPCs.
                Actor picked = None
                int face = DPLC:Plugin.AgentFaceForm(agentFor, DPLC:Plugin.ZoneFaction(zone))
                if face != 0
                    ActorBase faceBase = Game.GetFormFromFile(face, "Fallout4.esm") as ActorBase
                    if faceBase
                        picked = ctl.PDistantCursor.PlaceActorAtMe(faceBase)
                    endif
                endif
                int round = 0
                while round < 3 && !picked
                    Actor[] some = DPLC:MoraleAndCrowd.SpawnGroup(ctl, ctl.PDistantCursor, DPLC:Plugin.ZoneFaction(zone), 4, 360.0, 0.0, 80.0, None, 3)
                    int c = 0
                    while c < some.Length
                        ActorBase lb = some[c].GetLeveledActorBase()
                        if !picked && lb && lb.GetSex() == wantSex && !DPLC:Plugin.IsLegendaryName(some[c].GetDisplayName())
                            picked = some[c]
                        else
                            some[c].Delete()
                        endif
                        c += 1
                    endwhile
                    if some.Length == 0
                        round = 3
                    endif
                    round += 1
                endwhile
                if !picked
                    ctl.PAgentSpawnAfter = Utility.GetCurrentRealTime() + 30.0  ; none of the right sex this time: again soon
                    DPLC:Plugin.NoteDiagnostic("Disguised agent: no body of the right sex in 12 tries at " + zones[i])
                endif
                if picked
                    Actor newAgent = picked
                    ctl.PAgentActor = newAgent
                    StashBody(ctl, newAgent, agentFor)
                    newAgent.SetValue(Game.GetAggressionAV(), 0.0)
                    ; His name shows who he is and what he passes for: "Agent Walter
                    ; Nash (Gunner Private)". A levelled actor's base is his own
                    ; (a temporary form, FF......), so renaming it names him alone.
                    ApplyAgentName(newAgent, agentFor)
                    if newAgent.IsSneaking()
                        newAgent.StartSneaking()  ; he waits standing, like one of them
                    endif
                    ; No sign on him (it would give him away to them): he stays in their
                    ; faction, and is our ally too, so neither side shoots him; the
                    ; player's crosshair shows him friendly.
                    Faction ally = Game.GetFormFromFile(ctl.PLAYER_ALLY_FACTION, "Fallout4.esm") as Faction
                    Faction minutemen = Game.GetFormFromFile(ctl.MINUTEMEN_FACTION, "Fallout4.esm") as Faction
                    if ally
                        newAgent.AddToFaction(ally)
                    endif
                    if minutemen
                        newAgent.AddToFaction(minutemen)
                    endif
                    newAgent.IgnoreFriendlyHits(true)
                    DPLC:Plugin.RegisterAgent3D(newAgent, agentFor, zones[i])
                    newAgent.StopCombat()
                    ctl.PAgentZone = zones[i]
                    ctl.PAgentTold = false
                    ctl.PAgentNextMoveAt = Utility.GetCurrentRealTime() + 40.0
                    SettleAgent(ctl, newAgent, wait[0], wait[1], at[2])
                    AgentMarker(ctl, newAgent)
                    Debug.Notification("Our agent waits near here.")
                endif
            endif
            return
        endif
        i += 1
    endwhile
EndFunction

; ---------------------------------------------------------------- named soldiers in 3D

; Named soldiers use their roster face. DPLC.esp supplies fixed faces with compatible Minutemen inventory.
; The DLL leaves out soldiers already standing elsewhere. Returns any bodies replaced in the caller's array.
; abKeepClothes: names only, no rank kit and no face of his own (not used by the crew any more)
Actor[] Function AssignNamedSoldiers(Actor[] akMen, int aiZone, string asNode, int aiBattle, int aiMax, bool abKeepClothes = false) global
    Actor[] gone = new Actor[0]
    if akMen.Length == 0 || aiMax <= 0
        return gone
    endif
    int[] ids = DPLC:Plugin.SoldiersForContext(aiZone, asNode, aiBattle, aiMax)
    if ids.Length == 0
        return gone
    endif
    int[] appearance = DPLC:Plugin.SoldierAppearanceRows(ids, abKeepClothes)
    int[] sexes = DPLC:Plugin.GroupSexes(akMen)
    Actor[] dressMen = new Actor[0]
    int[] dressIds = new int[0]
    int k = 0
    while k < ids.Length && k * 2 + 1 < appearance.Length
        int want = appearance[k * 2]
        if want >= 0
            ActorBase face = None
            int faceId = appearance[k * 2 + 1]
            if faceId < 0
                face = Game.GetFormFromFile(0 - faceId, "DPLC.esp") as ActorBase
            elseif faceId > 0
                face = Game.GetFormFromFile(faceId, "Fallout4.esm") as ActorBase
            endif
            int m = sexes.Find(want)
            if m < 0 && face
                m = sexes.Find(1 - want)  ; his own face brings a body of his own sex
            endif
            if m >= 0
                sexes[m] = -1
                Actor man = akMen[m]
                if face && man.GetActorBase() != face
                    Actor body = man.PlaceActorAtMe(face)
                    if body
                        body.SetAngle(0.0, 0.0, man.GetAngleZ())
                        ObjectReference link = man.GetLinkedRef()
                        if link
                            body.SetLinkedRef(link)
                        endif
                        man.DisableNoWait()
                        man.Delete()
                        gone.Add(man)
                        akMen[m] = body
                        man = body
                    endif
                endif
                bool named = false
                if abKeepClothes
                    named = DPLC:Plugin.ApplySoldierName(man, ids[k])
                else
                    named = DPLC:Plugin.ApplySoldierIdentity(man, ids[k])
                    if faceId < 0  ; his own body in WATM's outfit: its levelled clothes rolled again
                        dressMen.Add(man)
                        dressIds.Add(ids[k])
                    endif
                endif
                ; every named body with where its face comes from: the same soldier must show the
                ; same face source in every scene (a different one: the face changed here)
                string own = ""
                if !face
                    own = " (no face of his own here: a generic body)"
                elseif man.GetActorBase() != face && man.GetLeveledActorBase() != face
                    own = " (his own body could not be placed)"
                endif
                DPLC:Plugin.NoteDiagnostic("Named body: roster " + ids[k] + ", named " + named + own + ": " + DPLC:Plugin.DescribeBody(man))
            endif
        endif
        k += 1
    endwhile
    if dressMen.Length > 0
        ; what they wear is read from their 3D: bodies just placed get it a few frames later
        int tries = 0
        while tries < 5 && !dressMen[dressMen.Length - 1].Is3DLoaded()
            Utility.Wait(0.1)
            tries += 1
        endwhile
        int d = 0
        while d < dressMen.Length
            KeepOutfit(dressMen[d], dressIds[d])
            d += 1
        endwhile
    endif
    return gone
EndFunction

; The clothes a named soldier was first placed in, put on him again each time he is placed:
; a new body rolls its outfit's levelled lists again (WATM's hat, mask, bag, gloves and coat),
; so without this he was dressed differently in every scene. Only what the outfit itself gave
; him (no kit of ours), so We Are The Minutemen's look is kept.
Function KeepOutfit(Actor akMan, int aiSoldier) global
    if !akMan || aiSoldier <= 0
        return
    endif
    if !akMan.Is3DLoaded()
        return  ; far from the player: dressed when he is placed near him
    endif
    int[] worn = WornArmor(akMan)
    int[] want = DPLC:Plugin.SoldierOutfit(aiSoldier)
    if want.Length == 0
        if worn.Length > 0
            DPLC:Plugin.SetSoldierOutfit(aiSoldier, worn)
        endif
        return
    endif
    Armor[] items = new Armor[0]
    int i = 0
    while i < want.Length
        Armor piece = Game.GetForm(want[i]) as Armor
        if !piece
            ; a form gone (a mod taken out, the load order changed): he keeps this body's clothes
            if worn.Length > 0
                DPLC:Plugin.SetSoldierOutfit(aiSoldier, worn)
            endif
            DPLC:Plugin.NoteDiagnostic("Outfit: soldier " + aiSoldier + " wore a form not in this game, dressed again")
            return
        endif
        items.Add(piece)
        i += 1
    endwhile
    i = 0
    while i < worn.Length
        if want.Find(worn[i]) < 0
            Form off = Game.GetForm(worn[i])
            if off
                akMan.UnequipItem(off, false, true)
                akMan.RemoveItem(off, 1, true)
            endif
        endif
        i += 1
    endwhile
    i = 0
    while i < items.Length
        if worn.Find(want[i]) < 0
            if akMan.GetItemCount(items[i]) == 0
                akMan.AddItem(items[i], 1, true)
            endif
            akMan.EquipItem(items[i], false, true)
        endif
        i += 1
    endwhile
EndFunction

; The armour and clothes an actor wears (each once), from the F4SE worn slots.
int[] Function WornArmor(Actor akMan) global
    int[] out = new int[0]
    int slot = 0
    while slot < 44
        Actor:WornItem w = akMan.GetWornItem(slot)
        if w
            Armor a = w.item as Armor
            if a
                int id = a.GetFormID()
                if out.Find(id) < 0
                    out.Add(id)
                endif
            endif
        endif
        slot += 1
    endwhile
    return out
EndFunction

; ---------------------------------------------------------------- live environment sync & smart camp lights

Function SyncEnvironmentTick(DPLC:Controller ctl) global
    float[] env = DPLC:Plugin.SyncEnvironment()
    if !env || env.Length < 4
        return
    endif
    ctl.PEnvWeather = env[0] as int
    ctl.PRadioFreedomOn = env[1] > 0.5
    bool wantLights = env[2] > 0.5
    if wantLights != ctl.PCampLightsOn
        ctl.PCampLightsOn = wantLights
        SyncCampLights(ctl, wantLights)
    endif
EndFunction

Function ToggleLightsInArray(ObjectReference[] akRefs, bool abOn) global
    if !akRefs
        return
    endif
    int k = 0
    while k < akRefs.Length
        ObjectReference r = akRefs[k]
        if r && !r.IsDeleted()
            Form base = r.GetBaseObject()
            if base && DPLC:Plugin.IsCampLightForm(base.GetFormID())
                if abOn
                    r.EnableNoWait()
                else
                    r.DisableNoWait()
                endif
            endif
        endif
        k += 1
    endwhile
EndFunction

Function SyncCampLights(DPLC:Controller ctl, bool abOn) global
    ToggleLightsInArray(ctl.PSetRefs, abOn)
    ToggleLightsInArray(ctl.PHeldCamp, abOn)
    ToggleLightsInArray(ctl.PCampPieces, abOn)
    ToggleLightsInArray(ctl.PPlacePieces, abOn)
EndFunction

Function StringCampPowerWires(ObjectReference[] akRefs) global
    if akRefs.Length < 2
        return
    endif
    ; one DLL call (2026-12-04: three script calls per camp piece took 0.5-0.9 s)
    int[] ids = DPLC:Plugin.StringCampWires(akRefs)
    int k = 0
    while k < ids.Length && akRefs.Length < 128
        ObjectReference wire = Game.GetForm(ids[k]) as ObjectReference
        if wire
            akRefs.Add(wire)
        endif
        k += 1
    endwhile
EndFunction

; ---------------------------------------------------------------- clean American flags at held places
; flags.json (tools/esm/flags.py): a flag that is not precombined is swapped (the game's ref
; disabled, ours in its place, restored when the place is lost); a precombined one is covered
; (ours laid over it, nothing of the game's touched). "dress": DPLC.esp's material swap puts
; the clean cloth / drape / bunting materials (tools/esm/clean_flags.py) on ours. With no such
; swap in DPLC.esp, dressed flags are not placed (the game's stay as they are).

MatSwap Function CleanFlagSwap(DPLC:Controller ctl) global
    int id = DPLC:Plugin.CleanFlagSwapId()
    if id <= 0
        return None
    endif
    MatSwap ms = Game.GetFormFromFile(id, "DPLC.esp") as MatSwap
    if !ms
        return None
    endif
    ; The remap list lives in the scripts (the esp's own list may differ). Set once a game run:
    ; the form keeps it until the game quits. Set on every pass before, ~250 calls with
    ; restore.json's paintings (seen 2026-11-29: flags took 1-2.3 s a pass).
    if DPLC:Plugin.CleanSwapIsSetUp()
        return ms
    endif
    ; restore.json's cleaned paintings join the flags (a Papyrus array holds 128)
    int extra = DPLC:Plugin.RestoreRemapCount()
    if extra > 121
        extra = 121
    endif
    MatSwap:RemapData[] maps = new MatSwap:RemapData[7]
    maps[0] = CleanFlagRemap("SetDressing\\ClothFlag01Alpha.BGSM", "DPLC\\Flags\\ClothFlag01Clean.BGSM")
    maps[1] = CleanFlagRemap("SetDressing\\ClothFlag01AlphaOneSided.BGSM", "DPLC\\Flags\\ClothFlag01CleanOneSided.BGSM")
    maps[2] = CleanFlagRemap("SetDressing\\Minutemen\\FlagMinutemen01.BGSM", "DPLC\\Flags\\FlagUSA01Clean.BGSM")
    maps[3] = CleanFlagRemap("SetDressing\\Minutemen\\FlagMinutemen01OneSided.BGSM", "DPLC\\Flags\\FlagUSA01CleanOneSided.BGSM")
    maps[4] = CleanFlagRemap("SetDressing\\Minutemen\\FlagMinutemen01Backlit.BGSM", "DPLC\\Flags\\FlagUSA01CleanBacklit.BGSM")
    maps[5] = CleanFlagRemap("SetDressing\\HalfCircleFlag01.BGSM", "DPLC\\Flags\\HalfCircleFlag01Clean.BGSM")
    maps[6] = CleanFlagRemap("SetDressing\\Signage\\FlagSwags01.BGSM", "DPLC\\Flags\\FlagSwags01Clean.BGSM")
    int k = 0
    while k < extra
        maps.Add(CleanFlagRemap(DPLC:Plugin.RestoreRemapSource(k), DPLC:Plugin.RestoreRemapTarget(k)))
        k += 1
    endwhile
    ms.SetRemapData(maps)
    DPLC:Plugin.MarkCleanSwapSetUp()
    return ms
EndFunction

MatSwap:RemapData Function CleanFlagRemap(string asSource, string asTarget) global
    MatSwap:RemapData r = new MatSwap:RemapData
    r.source = asSource
    r.target = asTarget
    r.colorIndex = -1.0
    return r
EndFunction

; Takes one placed flag away (its persistent swap cleared first, so the save keeps nothing).
; abKnownAlive: FlagRefStates already said it is there (saves asking IsDeleted, a frame).
Function DropPlacedFlag(ObjectReference akClean, ObjectReference akOrig, bool abSwap, bool abKnownAlive = false) global
    if abSwap && akOrig && !DPLC:Plugin.HasEnableParent(akOrig)
        akOrig.EnableNoWait()
    endif
    if akClean && (abKnownAlive || !akClean.IsDeleted())
        akClean.SetMaterialSwap(None)
        akClean.DisableNoWait()
        akClean.Delete()
    endif
EndFunction

; A pass costs a few script calls plus a few per flag it changes (2026-12-06): the DLL hands
; back only the rows to act on now (FlagPassRows) and lays what goes up in one call
; (SpawnFlagRows); at most FLAG_ADD up and FLAG_DROP taken away a pass, nearest first. Before,
; every row in reach cost a call each pass and each swap ~9 frames (flags up to 1.98 s a pass),
; and a cell change took every flag away in one pass. Returns true when a budget ran out (more
; to put up or take away): the Controller runs the next pass on the next tick, not three
; later (seen 2026-12-06: one of Faneuil Hall's five buntings stayed dirty until he went out
; and in again, the room's restored things had taken the passes before it).
bool Function CheckCapturedFlags(DPLC:Controller ctl) global
    int FLAG_ADD = 5
    int FLAG_DROP = 5
    int FLAG_MAX_UP = 300
    bool interior = !ctl.PTickOutdoors
    int[] keys = ctl.PFlagSwapKeys
    ObjectReference[] origs = ctl.PFlagSwapOrig
    ObjectReference[] cleans = ctl.PFlagSwapClean
    bool[] swaps = ctl.PFlagSwapIsSwap
    bool[] dressed = ctl.PFlagSwapDressed
    ; Lengths only: an empty array reads as false AND equals None (seen 2026-11-28: with no
    ; flag up this rebuilt all the arrays on every tick, 27-53 ms); the Controller's getters
    ; never hand back None.
    bool mismatch = keys.Length != origs.Length || keys.Length != cleans.Length || keys.Length != swaps.Length
    if mismatch || keys.Length != dressed.Length
        RestoreAllFlags(ctl)
        keys = ctl.PFlagSwapKeys
        origs = ctl.PFlagSwapOrig
        cleans = ctl.PFlagSwapClean
        swaps = ctl.PFlagSwapIsSwap
        dressed = ctl.PFlagSwapDressed
    endif
    MatSwap ms = None
    bool msAsked = false
    int dropped = 0
    ; every flag up asked in one call (IsDeleted / GetPositionX / Is3DLoaded on each ref waited
    ; a frame per call): -1 gone, 0 out of reach (far, or in an interior he is not in), 1 up,
    ; 2 up with its 3D. Out of reach ones go a few a pass (they are not seen meanwhile); outdoor
    ; ones stay up while he is inside.
    int[] states = DPLC:Plugin.FlagRefStates(cleans, ctl.PTickX, ctl.PTickY, 6500.0, interior)
    DPLC:Plugin.PerfMark("FlagsCheck")
    int p = keys.Length - 1
    while p >= 0
        ObjectReference c = cleans[p]
        int refState = -1
        if p < states.Length
            refState = states[p]
        endif
        ; debris cleared: the game's ref hidden, nothing of ours in its place; it stays hidden
        ; while the place is ours, far or near (shown again when the place is lost)
        bool clearOnly = c == None && swaps[p] && origs[p] != None
        bool goes = false
        if refState == -1 && !clearOnly
            goes = true
            DropPlacedFlag(None, origs[p], swaps[p])
        elseif refState == 0 && !clearOnly && dropped < FLAG_DROP
            goes = true
            DropPlacedFlag(c, origs[p], swaps[p], true)
            dropped += 1
        endif
        if goes
            keys.Remove(p)
            origs.Remove(p)
            cleans.Remove(p)
            swaps.Remove(p)
            dressed.Remove(p)
        elseif !dressed[p] && refState == 2
            ; the swap set on the ref before it was enabled is the engine's own way; this makes
            ; sure the 3D that loaded carries it
            if !msAsked
                ms = CleanFlagSwap(ctl)
                msAsked = true
            endif
            if ms
                c.ApplyMaterialSwap(ms)
            endif
            dressed[p] = true
        endif
        p -= 1
    endwhile
    DPLC:Plugin.PerfMark("FlagsExisting")
    ; only the rows to act on now, 6 ints each: [entryKey, origRefId, cleanFormId, isSwap,
    ; heldByUs, dress]; up and no longer held first, then held and not up, nearest first
    int dropRoom = FLAG_DROP - dropped
    if dropRoom < 0
        dropRoom = 0
    endif
    int[] r = DPLC:Plugin.FlagPassRows(ctl.PTickX, ctl.PTickY, 5500.0, interior, keys, FLAG_ADD, FLAG_MAX_UP, dropRoom)
    DPLC:Plugin.PerfMark("FlagsPlan")
    int n = r.Length / 6
    if n <= 0
        return dropped >= FLAG_DROP
    endif
    int[] rows = new int[0]  ; what goes up: laid down by the DLL in one call below
    int addRows = 0
    int dropRows = 0
    int i = 0
    while i < n
        int b = i * 6
        int entryKey = r[b]
        bool isSwap = r[b + 3] != 0
        bool heldByUs = r[b + 4] != 0
        bool dress = r[b + 5] != 0
        int idx = keys.Find(entryKey)
        if heldByUs
            addRows += 1
        else
            dropRows += 1
        endif
        if !heldByUs
            if idx >= 0
                DropPlacedFlag(cleans[idx], origs[idx], swaps[idx])
                keys.Remove(idx)
                origs.Remove(idx)
                cleans.Remove(idx)
                swaps.Remove(idx)
                dressed.Remove(idx)
            endif
        elseif idx < 0 && isSwap && r[b + 2] == 0
            ; debris carried out: the game's own ref (never precombined) hidden, nothing put there
            ObjectReference junk = Game.GetForm(r[b + 1]) as ObjectReference
            if junk
                junk.DisableNoWait()
                keys.Add(entryKey)
                origs.Add(junk)
                cleans.Add(None)
                swaps.Add(true)
                dressed.Add(true)
            endif
        elseif idx < 0
            if dress && !msAsked
                ms = CleanFlagSwap(ctl)
                msAsked = true
            endif
            if !dress || ms  ; no clean swap in DPLC.esp: the game's flag stays as it is
                rows.Add(i)
            endif
        endif
        i += 1
    endwhile
    bool more = dropped >= FLAG_DROP || addRows >= FLAG_ADD || (dropRoom > 0 && dropRows >= dropRoom)
    if rows.Length == 0
        return more
    endif
    ; ours and the swaps' stand-ins laid down, turned and scaled by the DLL in one call; one to be
    ; dressed comes disabled: the material swap set before it is shown (the engine's own order)
    int[] spawned = DPLC:Plugin.SpawnFlagRows(rows)
    DPLC:Plugin.PerfMark("FlagsSpawn")
    int j = 0
    while j < rows.Length
        int b = rows[j] * 6
        int refId = 0
        if j < spawned.Length
            refId = spawned[j]
        endif
        ObjectReference clean = None
        if refId != 0
            clean = Game.GetForm(refId) as ObjectReference
        endif
        if clean
            bool isSwap = r[b + 3] != 0
            bool wantDress = r[b + 5] != 0
            ObjectReference orig = None
            if isSwap
                ; Fallout4.esm: its local FormID is its FormID (the DLL checked it is loaded)
                orig = Game.GetForm(r[b + 1]) as ObjectReference
            endif
            if isSwap && !orig
                clean.DisableNoWait()
                clean.Delete()
            else
                if wantDress
                    clean.SetMaterialSwap(ms)
                    clean.EnableNoWait()
                endif
                if isSwap
                    orig.DisableNoWait()  ; the game's own ref hidden, ours stands in its place
                endif
                keys.Add(r[b])
                origs.Add(orig)
                cleans.Add(clean)
                swaps.Add(isSwap)
                dressed.Add(!wantDress)
            endif
        endif
        j += 1
    endwhile
    return more
EndFunction

Function RestoreAllFlags(DPLC:Controller ctl) global
    ObjectReference[] origs = ctl.PFlagSwapOrig
    ObjectReference[] cleans = ctl.PFlagSwapClean
    bool[] swaps = ctl.PFlagSwapIsSwap
    int n = cleans.Length
    if origs.Length > n
        n = origs.Length
    endif
    int k = 0
    while k < n
        ObjectReference o = None
        if k < origs.Length
            o = origs[k]
        endif
        ObjectReference c = None
        if k < cleans.Length
            c = cleans[k]
        endif
        DropPlacedFlag(c, o, k < swaps.Length && swaps[k])
        k += 1
    endwhile
    ctl.PFlagSwapKeys = new int[0]
    ctl.PFlagSwapOrig = new ObjectReference[0]
    ctl.PFlagSwapClean = new ObjectReference[0]
    ctl.PFlagSwapIsSwap = new bool[0]
    ctl.PFlagSwapDressed = new bool[0]
    ctl.PFlagSwapCell = None
EndFunction
; ---------------------------------------------------------------- compact interior held lobby post

Function CheckInteriorPost(DPLC:Controller ctl) global
    if ctl.PTickOutdoors || ctl.PInsideBattle != 0
        if ctl.PIntPostCell != None
            HideInteriorPost(ctl)
        endif
        return
    endif
    Actor player = DPLC:WorldData.Me(ctl)
    if !player
        return
    endif
    Cell curCell = player.GetParentCell()
    if !curCell
        return
    endif
    if ctl.PIntPostCell != None && ctl.PIntPostCell == curCell
        return
    endif
    if ctl.PIntPostCell != None
        HideInteriorPost(ctl)
    endif
    ObjectReference[] pieces = new ObjectReference[0]
    ctl.PIntPostPieces = pieces
    ; the men sleep where the place's own people slept (Bethesda's beds): a lamp or a footlocker
    ; by each, so the beds read as ours
    int dressed = DressInteriorBeds(pieces)
    DPLC:Plugin.PerfMark("IntPostBeds")
    float[] anc = DPLC:Plugin.InteriorCampAnchorHere()
    if anc.Length < 5
        if dressed > 0
            ctl.PIntPostMen = new Actor[0]
            ctl.PIntPostCell = curCell
            DPLC:Plugin.NoteDiagnostic("Interior beds taken: " + dressed + " (no post room here)")
        endif
        return
    endif
    float ax = anc[0]
    float ay = anc[1]
    float az = anc[2]
    float heading = anc[3]
    ; The pieces need room: a sandbag line alone is about 200 wide. Seen 2026-11-27 at
    ; Faneuil Hall: radius 66 stacked the flag, sandbags and bedroll into each other. Where
    ; the clear floor is small the post is just the flag, a crate and a lamp.
    float clear = anc[4]
    float r = clear * 0.8
    if r > 260.0
        r = 260.0
    elseif r < 110.0
        r = 110.0
    endif
    bool roomy = clear >= 180.0
    float fx = Math.Sin(heading)
    float fy = Math.Cos(heading)
    float rx = fy
    float ry = -fx

    Actor[] men = new Actor[0]
    ctl.PIntPostMen = men

    int[] forms = new int[5]
    float[] tfs = new float[30]
    ; 1 Minutemen flag behind anchor
    forms[0] = 0x0016BD74
    tfs[0] = ax - fx * (r * 0.7)
    tfs[1] = ay - fy * (r * 0.7)
    tfs[2] = az
    tfs[3] = 0.0
    tfs[4] = 0.0
    tfs[5] = heading
    ; 1 sandbag barricade forward facing heading
    forms[1] = 0x00072A0C
    tfs[6] = ax + fx * (r * 0.8)
    tfs[7] = ay + fy * (r * 0.8)
    tfs[8] = az
    tfs[9] = 0.0
    tfs[10] = 0.0
    tfs[11] = heading
    ; 1 supply crate (0x000211F6) and 1 lit OilLampOn (0x0008E7C5) to the side
    forms[2] = 0x000211F6
    tfs[12] = ax + rx * (r * 0.65) + fx * (r * 0.25)
    tfs[13] = ay + ry * (r * 0.65) + fy * (r * 0.25)
    tfs[14] = az
    tfs[15] = 0.0
    tfs[16] = 0.0
    tfs[17] = heading + 15.0
    forms[3] = 0x0008E7C5
    tfs[18] = ax + rx * (r * 0.65) - fx * (r * 0.25)
    tfs[19] = ay + ry * (r * 0.65) - fy * (r * 0.25)
    tfs[20] = az
    tfs[21] = 0.0
    tfs[22] = 0.0
    tfs[23] = heading
    ; 1 bedroll behind and to the other side
    forms[4] = ctl.BEDROLL_FORM
    tfs[24] = ax - fx * (r * 0.55) - rx * (r * 0.6)
    tfs[25] = ay - fy * (r * 0.55) - ry * (r * 0.6)
    tfs[26] = az
    tfs[27] = 0.0
    tfs[28] = 0.0
    tfs[29] = heading + 90.0
    if !roomy
        forms[1] = 0  ; no sandbag line
        forms[4] = 0  ; no bedroll
    endif

    int[] spawned = DPLC:Plugin.SpawnRefsBatch(forms, tfs, true)
    int okCount = 0
    if spawned.Length > 0
        int k = 0
        while k < spawned.Length
            if spawned[k] != 0
                okCount += 1
                ObjectReference piece = Game.GetForm(spawned[k]) as ObjectReference
                if piece && pieces.Length < 128
                    pieces.Add(piece)
                endif
            endif
            k += 1
        endwhile
    endif
    if okCount == 0
        int j = 0
        while j < 5
            PlaceInteriorPiece(player, pieces, forms[j], tfs[j * 6], tfs[j * 6 + 1], tfs[j * 6 + 2], tfs[j * 6 + 5])
            j += 1
        endwhile
    endif

    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    float[] playerSpot = DPLC:Plugin.RefSpot(player)
    DPLC:Plugin.PerfMark("IntPostPieces")
    int m = 0
    while soldier && playerSpot.Length >= 3 && m < 2
        Actor man = player.PlaceActorAtMe(soldier)
        if man
            float sideSign = 1.0
            if m == 1
                sideSign = -1.0
            endif
            float gx = ax + rx * (r * 0.45 * sideSign)
            float gy = ay + ry * (r * 0.45 * sideSign)
            man.MoveTo(player, gx - playerSpot[0], gy - playerSpot[1], az - playerSpot[2], false)
            man.SetAngle(0.0, 0.0, heading)
            man.MoveToNearestNavmeshLocation()
            men.Add(man)
        endif
        m += 1
    endwhile
    DPLC:Plugin.PerfMark("IntPostGuards")
    AssignNamedSoldiers(men, -1, "", 0, 2)
    ctl.PIntPostCell = curCell
    DPLC:Plugin.NoteDiagnostic("Interior post shown: " + pieces.Length + " pieces (" + dressed + " by the beds), " + men.Length + " guards, radius " + (r as int))
EndFunction

; A lit lamp or a footlocker beside each of the place's own beds in this cell (at most 8), in
; akPieces (tracked, deleted with the post). Returns how many were placed.
int Function DressInteriorBeds(ObjectReference[] akPieces) global
    float[] beds = DPLC:Plugin.InteriorBedsHere()
    int n = beds.Length / 4
    if n <= 0
        return 0
    endif
    if n > 8
        n = 8
    endif
    int[] forms = new int[n]
    float[] tfs = new float[48]
    int i = 0
    while i < n
        float h = beds[i * 4 + 3]
        float rx = Math.Cos(h)
        float ry = -Math.Sin(h)
        float side = 70.0
        forms[i] = 0x0008E7C5  ; OilLampOn
        if i % 2 == 1
            side = -78.0
            forms[i] = 0x0018C1D8  ; FootLocker01_Static
        endif
        tfs[i * 6] = beds[i * 4] + rx * side
        tfs[i * 6 + 1] = beds[i * 4 + 1] + ry * side
        tfs[i * 6 + 2] = beds[i * 4 + 2]
        tfs[i * 6 + 3] = 0.0
        tfs[i * 6 + 4] = 0.0
        tfs[i * 6 + 5] = h
        i += 1
    endwhile
    int[] spawned = DPLC:Plugin.SpawnRefsBatch(forms, tfs, true)
    int placed = 0
    int k = 0
    while k < spawned.Length
        if spawned[k] != 0
            ObjectReference piece = Game.GetForm(spawned[k]) as ObjectReference
            if piece && akPieces.Length < 128
                akPieces.Add(piece)
                placed += 1
            endif
        endif
        k += 1
    endwhile
    return placed
EndFunction

Function PlaceInteriorPiece(Actor akPlayer, ObjectReference[] akPieces, int aiForm, float afX, float afY, float afZ, float afRot) global
    Form base = Game.GetFormFromFile(aiForm, "Fallout4.esm")
    if !base || !akPlayer
        return
    endif
    ObjectReference piece = akPlayer.PlaceAtMe(base, 1, false, true, true)
    if piece
        DPLC:Plugin.PlaceRefTransform(piece, afX, afY, afZ, 0.0, 0.0, afRot)
        piece.EnableNoWait()
        akPieces.Add(piece)
    endif
EndFunction

Function HideInteriorPost(DPLC:Controller ctl) global
    Actor[] men = ctl.PIntPostMen
    int k = 0
    while k < men.Length
        Actor m = men[k]
        if m
            if !m.IsDead()
                DPLC:Plugin.UnregisterSoldier3D(m)
            endif
            if !m.IsDeleted()
                m.DisableNoWait()
                m.Delete()
            endif
        endif
        k += 1
    endwhile
    ObjectReference[] pieces = ctl.PIntPostPieces
    k = 0
    while k < pieces.Length
        ObjectReference p = pieces[k]
        if p && !p.IsDeleted()
            p.DisableNoWait()
            p.Delete()
        endif
        k += 1
    endwhile
    ctl.PIntPostMen = new Actor[0]
    ctl.PIntPostPieces = new ObjectReference[0]
    ctl.PIntPostCell = None
EndFunction

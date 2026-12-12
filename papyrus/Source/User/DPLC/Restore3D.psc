Scriptname DPLC:Restore3D Hidden
{The work crew at a place we hold that is being put back together (2026-12-04): Minutemen at the
game's own work furniture (hammering, wrench work, painting, sweeping) on the next things to be
put back, a foreman with a clipboard by the materials, the materials themselves as the game's
planks, pallets, cinder blocks and toolbox. All placed by us, tracked and deleted when he leaves
the place, when the crew moves on to the next job and on every load.}

; The crew's job at the place where he stands, checked every few ticks.
Function CheckCrew(DPLC:Controller ctl) global
    string site = ""
    if ctl.PTickOutdoors
        site = DPLC:Plugin.RestoreHere(ctl.PTickX, ctl.PTickY, ctl.CREW_REACH, false)
    else
        site = DPLC:Plugin.RestoreHere(0.0, 0.0, 0.0, true)
    endif
    string jobKey = ""
    float[] st = new float[0]
    Cell room = None
    if site != ""
        st = DPLC:Plugin.RestoreStatus(site)
        if st.Length >= 27 && st[0] > 0.5 && st[1] >= 0.0
            ; the job: the next kind, how many are back, waiting or working
            int done = 0
            int k = 0
            while k < 4
                done += st[4 + k * 2] as int
                k += 1
            endwhile
            done += (st[23] as int) + (st[25] as int)  ; debris and fittings
            int cellID = 0
            if !ctl.PTickOutdoors
                room = DPLC:WorldData.Me(ctl).GetParentCell()
                if room
                    cellID = room.GetFormID()
                endif
            endif
            jobKey = site + "|" + cellID + "|" + (st[1] as int) + "|" + done + "|" + (st[2] > 0.5)
        endif
    endif
    UpdateStatus(ctl, site, st)
    DPLC:Plugin.PerfMark("CrewStatus")
    if jobKey == ctl.PCrewKey
        if ctl.PCrewMen.Length > 0
            SnapCrew(ctl)
        endif
        return
    endif
    ObjectReference clipboard = None
    bool reuse = jobKey != "" && site == ctl.PCrewSite && ctl.PCrewMen.Length > 0
    if reuse
        ; the crew and the foreman's station stay for the next job only where he is now: the same room,
        ; or outside as before. Kept on the way out of a building, the station left the materials at
        ; the room's own coordinates (z 4800 at Faneuil Hall, 2026-12-12: 5 of 12 pieces refused).
        ObjectReference[] previousSpots = ctl.PCrewSpots
        Cell where = None
        if previousSpots.Length > 0 && previousSpots[0]
            where = previousSpots[0].GetParentCell()
        endif
        if room
            reuse = where == room
        else
            reuse = where && !where.IsInterior()
        endif
    endif
    if reuse
        clipboard = ForemanClipboard(ctl)
        HideCrewProps(ctl, clipboard)
    else
        HideCrew(ctl)
    endif
    DPLC:Plugin.PerfMark("CrewCleanup")
    ctl.PCrewKey = jobKey
    if jobKey != ""
        ShowCrew(ctl, site, st, clipboard)
    endif
EndFunction

ObjectReference Function ForemanClipboard(DPLC:Controller ctl) global
    Form base = Game.GetFormFromFile(0x00183AD4, "Fallout4.esm")
    if !base
        return None
    endif
    ObjectReference[] spots = ctl.PCrewSpots
    int i = 0
    while i < spots.Length
        if spots[i] && spots[i].GetBaseObject() == base
            return spots[i]
        endif
        i += 1
    endwhile
    return None
EndFunction

Function ShowCrew(DPLC:Controller ctl, string asSite, float[] afStatus, ObjectReference akClipboard) global
    Actor player = DPLC:WorldData.Me(ctl)
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    if !soldier || !player
        HideCrew(ctl)
        return
    endif
    bool waiting = afStatus[2] > 0.5
    float[] jobs = DPLC:Plugin.RestoreCrewJobs(asSite, ctl.CREW_MAX)
    if jobs.Length < 4
        HideCrew(ctl)
        return
    endif
    ; Everything the crew uses, set on the ground in one DLL call (2026-12-04: piece by piece
    ; from here it took 1-3 s); isSpot marks the work furniture a man goes into.
    int[] forms = new int[0]
    float[] xyzh = new float[0]
    bool[] isSpot = new bool[0]
    ; the materials pile and the foreman: a few steps off the first job
    float px = jobs[0] + 220.0
    float py = jobs[1] + 120.0
    float pz = jobs[2]
    if akClipboard
        px = akClipboard.GetPositionX() - 60.0
        py = akClipboard.GetPositionY() + 160.0
        pz = akClipboard.GetPositionZ()
    else
        AddPiece(forms, xyzh, isSpot, 0x00183AD4, px + 60.0, py - 160.0, pz, 0.0, true)  ; NPCClipboardWithPen
    endif
    AddPiece(forms, xyzh, isSpot, 0x0001F76D, px, py, pz, 15.0, false)  ; Looseplanks01
    AddPiece(forms, xyzh, isSpot, 0x000C3884, px + 110.0, py - 40.0, pz, 0.0, false)  ; WoodPallet01
    AddPiece(forms, xyzh, isSpot, 0x001E00, px - 90.0, py + 70.0, pz, 30.0, false)  ; CinderBlockSquare01
    AddPiece(forms, xyzh, isSpot, 0x0022BC83, px + 40.0, py + 90.0, pz, 80.0, false)  ; LoadScreenToolBox01
    AddPiece(forms, xyzh, isSpot, 0x00024855, px - 60.0, py - 110.0, pz, 110.0, false)  ; Sawhorse01
    ; waiting for materials: the foreman alone, the crew stood down
    int j = 0
    while !waiting && j + 3 < jobs.Length
        int kind = jobs[j + 3] as int
        int tool = 0x000D96BF  ; NPCKneelHammerHorizontal (boards)
        if kind == 0
            tool = 0x000D96C9  ; NPCStandHammerVertical (a flag by a statue)
        elseif kind == 2
            tool = 0x000D96CD  ; NPCStandWrenchVertical (a lamp)
            AddPiece(forms, xyzh, isSpot, 0x000E7D9B, jobs[j] + 60.0, jobs[j + 1] - 50.0, jobs[j + 2], 0.0, false)  ; StepLadderOpen
        elseif kind == 3
            tool = 0x0011E6C7  ; NPCPaintWall (a painting)
        endif
        AddPiece(forms, xyzh, isSpot, tool, jobs[j] + 70.0, jobs[j + 1] + 70.0, jobs[j + 2], Utility.RandomFloat(0.0, 360.0), true)
        j += 4
    endwhile
    if !waiting && (afStatus[4] < afStatus[5] || afStatus[6] < afStatus[7])
        ; boards or flags still to do: one sweeps up round the first job
        AddPiece(forms, xyzh, isSpot, 0x000366B6, jobs[0] - 180.0, jobs[1] - 60.0, jobs[2], Utility.RandomFloat(0.0, 360.0), true)  ; NPCPushBroomSweep
    endif
    DPLC:Plugin.PerfMark("CrewPlan")
    int[] ids = DPLC:Plugin.SpawnCrewBatch(forms, xyzh, isSpot)
    if !akClipboard && ids.Length > 0 && ids[0] == 0 && !ctl.PTickOutdoors
        ; A balcony may have no room around the clipboard. Try the room's known camp floor.
        float[] anchor = DPLC:Plugin.InteriorCampAnchorHere()
        int extra = 0
        if anchor.Length >= 4
            extra = FindForemanFloor(anchor[0], anchor[1], anchor[2], anchor[3])
        endif
        if extra == 0
            ; The player's loaded room is authoritative when a site has no authored anchor.
            extra = FindForemanFloor(player.GetPositionX(), player.GetPositionY(), player.GetPositionZ(), player.GetAngleZ())
        endif
        ids[0] = extra
    endif
    DPLC:Plugin.PerfMark("CrewProps")
    ObjectReference[] props = new ObjectReference[0]
    ObjectReference[] spots = new ObjectReference[0]
    Actor[] men = new Actor[0]
    ; the crew's own people by job, in the work outfit with Minutemen faces (DPLC.esp, CK part Z;
    ; balance crewCarpenter / crewLabourer / crewForeman): the foreman at the clipboard, a
    ; labourer at the broom, carpenters at the hammering, wrench and paint work; the plain
    ; Minutemen soldier while the esp has none
    ActorBase[] bases = new ActorBase[3]
    int jb = 0
    while jb < 3
        int bid = DPLC:Plugin.CrewBaseId(jb)
        if bid > 0
            bases[jb] = Game.GetFormFromFile(bid, "DPLC.esp") as ActorBase
        endif
        if !bases[jb]
            bases[jb] = soldier
        endif
        jb += 1
    endwhile
    Actor[] had = ctl.PCrewMen  ; the men of the job before at this place (none after HideCrew)
    ActorBase[] hadBase = new ActorBase[0]
    bool[] used = new bool[0]
    int hb = 0
    while hb < had.Length
        ActorBase ab = None
        if had[hb] && !had[hb].IsDead()
            ab = had[hb].GetActorBase()
        endif
        hadBase.Add(ab)  ; None for one dead or gone: never taken again, deleted below
        used.Add(false)
        hb += 1
    endwhile
    if akClipboard
        ; The foreman's station belongs to the room, not to the changing job list.
        props.Add(akClipboard)
        int oldForeman = ctl.PCrewSpots.Find(akClipboard)
        Actor foreman = None
        if oldForeman >= 0 && oldForeman < had.Length && hadBase[oldForeman]
            foreman = had[oldForeman]
            used[oldForeman] = true
        else
            foreman = akClipboard.PlaceActorAtMe(bases[2])
            if foreman
                DPLC:Plugin.NameCrewMan(foreman, 2)
            endif
        endif
        if foreman
            men.Add(foreman)
            spots.Add(akClipboard)
        endif
    endif
    int i2 = 0
    while i2 < ids.Length
        ObjectReference piece = None
        if ids[i2] != 0
            piece = Game.GetForm(ids[i2]) as ObjectReference
        endif
        if piece
            props.Add(piece)
            if isSpot[i2]
                ActorBase want = bases[0]
                if forms[i2] == 0x00183AD4  ; NPCClipboardWithPen
                    want = bases[2]
                elseif forms[i2] == 0x000366B6  ; NPCPushBroomSweep
                    want = bases[1]
                endif
                Actor man = None
                int k2 = 0
                while !man && k2 < had.Length  ; one of the job before, in the same clothes
                    if !used[k2] && hadBase[k2] && hadBase[k2] == want
                        man = had[k2]
                        used[k2] = true
                    endif
                    k2 += 1
                endwhile
                if !man
                    man = piece.PlaceActorAtMe(want)
                    if man
                        int job = 0  ; their own names, never a soldier's (the roster's men stand elsewhere)
                        if want == bases[1]
                            job = 1
                        elseif want == bases[2]
                            job = 2
                        endif
                        DPLC:Plugin.NameCrewMan(man, job)
                    endif
                endif
                if man
                    men.Add(man)
                    spots.Add(piece)
                endif
            endif
        endif
        i2 += 1
    endwhile
    RefCollectionAlias atWork = DPLC:Watch.Crowd(ctl)
    int put = 0
    while put < men.Length
        PutToWork(atWork, men[put], spots[put])
        put += 1
    endwhile
    int reuse = 0
    while reuse < had.Length  ; those this job has no place for
        if had[reuse] && !used[reuse]
            if atWork
                atWork.RemoveRef(had[reuse])
            endif
            if !had[reuse].IsDead()
                DPLC:Plugin.UnregisterSoldier3D(had[reuse])
            endif
            had[reuse].DisableNoWait()
            had[reuse].Delete()
        endif
        reuse += 1
    endwhile
    ctl.PCrewMen = men
    ctl.PCrewSpots = spots
    ctl.PCrewProps = props
    ctl.PCrewSite = asSite
    ctl.PCrewUnsnapped = 0
    DPLC:Plugin.PerfMark("CrewActors")
    SnapCrew(ctl, true)
    string what = "working"
    if waiting
        what = "waiting for materials"
    endif
    DPLC:Plugin.NoteDiagnostic("Crew at " + DPLC:Plugin.RestoreName(asSite) + ": " + men.Length + " men, " + props.Length + " pieces, " + what)
EndFunction

; A crewman to his work furniture, by the package of the watch (DPLC_PostWatch: use the furniture
; he is linked to, and stay at it): he walks there himself and keeps at it. Put into it by script
; alone, his own people's package (the Minutemen's, from his template) took him out again and he
; wandered off.
Function PutToWork(RefCollectionAlias akAtWork, Actor akMan, ObjectReference akSpot) global
    if !akMan || !akSpot
        return
    endif
    akMan.SetLinkedRef(akSpot)
    if akAtWork && akAtWork.Find(akMan) < 0
        akAtWork.AddRef(akMan)
    endif
    akMan.EvaluatePackage()
EndFunction

int Function FindForemanFloor(float x, float y, float z, float heading) global
    int[] forms = new int[0]
    float[] positions = new float[0]
    bool[] work = new bool[0]
    AddPiece(forms, positions, work, 0x00183AD4, x + 144.0, y, z, heading, true)
    int[] result = DPLC:Plugin.SpawnCrewBatch(forms, positions, work)
    if result.Length > 0
        return result[0]
    endif
    return 0
EndFunction

; Each man into his work furniture once his 3D is there (a man without it cannot be snapped:
; "Cannot call SnapIntoInteraction on actors without 3D", 11 times in the 2026-12-04 play);
; those not yet loaded are tried again on the next crew pass.
; Every man asked in one DLL call; only those ready are snapped (2026-12-06: four calls a man on
; every pass while their 3D never came, some 270 ms a pass).
; Only a man already near the furniture is put straight into it; the others walk to it by their
; package (PutToWork), asked again on each pass until they are there (asked once only, before their
; 3D came, they never set out: "4 away from furniture" for the rest of the job, 2026-12-12).
Function SnapCrew(DPLC:Controller ctl, bool abInitial = false) global
    Actor[] men = ctl.PCrewMen
    ObjectReference[] spots = ctl.PCrewSpots
    int[] st = DPLC:Plugin.CrewSnapStates(men, spots)
    int loading = 0
    int refused = 0
    int accepted = 0
    int working = 0
    int walking = 0
    RefCollectionAlias atWork = DPLC:Watch.Crowd(ctl)
    int k = 0
    while k < st.Length && k < men.Length && k < spots.Length
        if st[k] == 1
            Disarm(men[k])
            if men[k].SnapIntoInteraction(spots[k])
                accepted += 1
            else
                refused += 1
            endif
        elseif st[k] == 2
            loading += 1
        elseif st[k] == 3
            working += 1
        elseif st[k] == 4
            walking += 1
            if !men[k].IsInCombat()
                Disarm(men[k])
                if atWork
                    PutToWork(atWork, men[k], spots[k])
                else  ; a quest from before the watch's package
                    Var[] args = new Var[2]
                    args[0] = spots[k]
                    args[1] = 0.0
                    men[k].CallFunctionNoWait("PathToReference", args)
                endif
            endif
        endif
        k += 1
    endwhile
    int remaining = loading + refused + accepted + walking
    if abInitial || refused > 0 || remaining != ctl.PCrewUnsnapped
        DPLC:Plugin.NoteDiagnostic("Crew work at " + ctl.PCrewSite + ": " + working + " in furniture, " + accepted + " snap accepted, " + refused + " refused, " + loading + " waiting for 3D, " + walking + " away from furniture")
    endif
    ctl.PCrewUnsnapped = remaining
EndFunction

Function Disarm(Actor akMan) global
    int tries = 0
    Weapon w = akMan.GetEquippedWeapon()
    while w && tries < 3
        akMan.UnequipItem(w, true, true)
        akMan.RemoveItem(w, 99, true)
        w = akMan.GetEquippedWeapon()
        tries += 1
    endwhile
EndFunction

Function AddPiece(int[] aiForms, float[] afXYZH, bool[] abSpot, int aiForm, float x, float y, float z, float afHeading, bool abSpot2) global
    aiForms.Add(aiForm)
    afXYZH.Add(x)
    afXYZH.Add(y)
    afXYZH.Add(z)
    afXYZH.Add(afHeading)
    abSpot.Add(abSpot2)
EndFunction

; The bar at the top of the HUD (DPLCStatus.swf, the game's own workshop resource bar) while
; he is at a place of ours being put back together: how many of each kind are back, the crew,
; the materials on hand. Sent only when it changes; cleared when he leaves.
Function UpdateStatus(DPLC:Controller ctl, string asSite, float[] st) global
    string title = ""
    string rows = ""
    string mats = ""
    if asSite != "" && st.Length >= 23 && st[0] > 0.5
        title = DPLC:Plugin.RestoreName(asSite)
        string[] icons = new string[4]
        icons[0] = "Happy"   ; flags
        icons[1] = "Safety"  ; boards
        icons[2] = "Power"   ; lamps
        icons[3] = "Happy"   ; paintings
        string[] kinds = DPLC:PlacesPage.KindNames()
        int k = 0
        while k < 4
            int total = st[5 + k * 2] as int
            if total > 0
                if rows != ""
                    rows += ";"
                endif
                rows += icons[k] + "|" + kinds[k] + "|" + (st[4 + k * 2] as int) + "/" + total
            endif
            k += 1
        endwhile
        string crew = "done"
        if st[1] >= 0.0
            crew = "at work"
            if st[2] > 0.5
                crew = "waiting"
            endif
        endif
        rows += ";People|Crew|" + crew
        mats = DPLC:PlacesPage.MaterialsText(st, 12)
        if st[17] >= 1.0
            mats += "   on the way " + (st[17] as int)
        endif
    endif
    string text = title + "#" + rows + "#" + mats
    if text == ctl.PStatusText
        return
    endif
    if ctl.PStatusPath == "" || !(UI.Get("HUDMenu", ctl.PStatusPath + ".alive") as bool)
        if ctl.PStatusPath != ""
            DPLC:Plugin.NoteDiagnostic("Status bar gone from the HUD (" + ctl.PStatusPath + "), loaded again")
        endif
        ctl.PStatusPath = ""
        if title == ""
            ctl.PStatusText = text  ; nothing to show and nothing up
            return
        endif
        if !ctl.PStatusLoading
            ctl.PStatusLoading = true
            UI.Load("HUDMenu", "root1", "DPLCStatus.swf", ctl, "OnStatusLoaded")
        endif
        return  ; shown on the next pass, once it is loaded
    endif
    ctl.PStatusText = text
    if title == ""
        UI.Invoke("HUDMenu", ctl.PStatusPath + ".Clear")
        return
    endif
    Var[] a = new Var[2]
    a[0] = title
    a[1] = rows
    UI.Invoke("HUDMenu", ctl.PStatusPath + ".SetStatus", a)
    Var[] m = new Var[1]
    m[0] = mats
    UI.Invoke("HUDMenu", ctl.PStatusPath + ".SetMaterials", m)
    ; what the bar itself says after the change (2026-12-11: loaded four times in a run, never
    ; seen on screen): shown, rows, the compass it follows found, alpha and visible
    string p = ctl.PStatusPath
    DPLC:Plugin.NoteDiagnostic("Status bar " + title + ": shown " + (UI.Get("HUDMenu", p + ".shown") as bool) + ", rows " + (UI.Get("HUDMenu", p + ".rowsShown") as int) + ", compass found " + (UI.Get("HUDMenu", p + ".hudFound") as bool) + ", alpha " + (UI.Get("HUDMenu", p + ".alpha") as float) + ", visible " + (UI.Get("HUDMenu", p + ".visible") as bool))
EndFunction

Function HideCrew(DPLC:Controller ctl) global
    Actor[] men = ctl.PCrewMen
    RefCollectionAlias atWork = None
    if men.Length > 0
        atWork = DPLC:Watch.Crowd(ctl)
    endif
    int k = 0
    while k < men.Length
        if men[k]
            if atWork
                atWork.RemoveRef(men[k])  ; out of the collection, or he stays in the save
            endif
            if !men[k].IsDead()
                DPLC:Plugin.UnregisterSoldier3D(men[k])
            endif
            men[k].DisableNoWait()
            men[k].Delete()
        endif
        k += 1
    endwhile
    HideCrewProps(ctl)
    ctl.PCrewMen = new Actor[0]
    ctl.PCrewUnsnapped = 0
    ctl.PCrewSite = ""
    ctl.PCrewKey = ""
EndFunction

; The crew's props and work furniture taken away (the men stay, for the next job here).
Function HideCrewProps(DPLC:Controller ctl, ObjectReference akKeep = None) global
    ObjectReference[] props = ctl.PCrewProps
    ObjectReference[] kept = new ObjectReference[0]
    int k = 0
    while k < props.Length
        if props[k] && props[k] != akKeep
            props[k].DisableNoWait()
            props[k].Delete()
        endif
        k += 1
    endwhile
    if akKeep
        kept.Add(akKeep)
    else
        ctl.PCrewSpots = new ObjectReference[0]
    endif
    ctl.PCrewProps = kept
EndFunction

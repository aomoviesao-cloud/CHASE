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
    if site != ""
        st = DPLC:Plugin.RestoreStatus(site)
        if st.Length >= 12 && st[0] > 0.5 && st[1] >= 0.0
            ; the job: the next kind, how many are back, waiting or working
            int done = 0
            int k = 0
            while k < 4
                done += st[4 + k * 2] as int
                k += 1
            endwhile
            jobKey = site + "|" + (st[1] as int) + "|" + done + "|" + (st[2] > 0.5)
        endif
    endif
    UpdateStatus(ctl, site, st)
    if jobKey == ctl.PCrewKey
        return
    endif
    HideCrew(ctl)
    ctl.PCrewKey = jobKey
    if jobKey != ""
        ShowCrew(ctl, site, st)
    endif
EndFunction

Function ShowCrew(DPLC:Controller ctl, string asSite, float[] afStatus) global
    Actor player = DPLC:WorldData.Me(ctl)
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    if !soldier || !player
        return
    endif
    bool waiting = afStatus[2] > 0.5
    float[] items = DPLC:Plugin.RestoreItems(asSite, 0)
    ; the jobs: the current one first, then the next not yet back (up to CREW_MAX)
    float[] jobs = new float[0]
    int i = 0
    while i + 5 < items.Length
        if items[i + 5] > 0.5
            AddJob(jobs, items, i)
        endif
        i += 6
    endwhile
    i = 0
    while i + 5 < items.Length && jobs.Length / 4 < ctl.CREW_MAX
        if items[i + 4] < 0.5 && items[i + 5] < 0.5
            AddJob(jobs, items, i)
        endif
        i += 6
    endwhile
    if jobs.Length < 4
        return
    endif
    ObjectReference[] props = new ObjectReference[0]
    Actor[] men = new Actor[0]
    ; the materials pile and the foreman: a few steps off the first job
    float px = jobs[0] + 220.0
    float py = jobs[1] + 120.0
    float pz = jobs[2]
    PlacePiece(ctl, player, props, 0x0001F76D, px, py, pz, 15.0)  ; Looseplanks01
    PlacePiece(ctl, player, props, 0x000C3884, px + 110.0, py - 40.0, pz, 0.0)  ; WoodPallet01
    PlacePiece(ctl, player, props, 0x001E00, px - 90.0, py + 70.0, pz, 30.0)  ; CinderBlockSquare01
    PlacePiece(ctl, player, props, 0x0022BC83, px + 40.0, py + 90.0, pz, 80.0)  ; LoadScreenToolBox01
    PlacePiece(ctl, player, props, 0x00024855, px - 60.0, py - 110.0, pz, 110.0)  ; Sawhorse01
    Actor foreman = WorkAt(ctl, player, soldier, props, 0x00183AD4, px + 60.0, py - 160.0, pz)  ; NPCClipboardWithPen
    if foreman
        men.Add(foreman)
    endif
    ; waiting for materials: the foreman alone, the crew stood down
    int j = 0
    while !waiting && j + 3 < jobs.Length
        int kind = jobs[j + 3] as int
        int tool = 0x000D96BF  ; NPCKneelHammerHorizontal (boards)
        if kind == 0
            tool = 0x000D96C9  ; NPCStandHammerVertical (a flag by a statue)
        elseif kind == 2
            tool = 0x000D96CD  ; NPCStandWrenchVertical (a lamp)
            PlacePiece(ctl, player, props, 0x000E7D9B, jobs[j] + 60.0, jobs[j + 1] - 50.0, jobs[j + 2], 0.0)  ; StepLadderOpen
        elseif kind == 3
            tool = 0x0011E6C7  ; NPCPaintWall (a painting)
        endif
        Actor man = WorkAt(ctl, player, soldier, props, tool, jobs[j] + 70.0, jobs[j + 1] + 70.0, jobs[j + 2])
        if man
            men.Add(man)
        endif
        j += 4
    endwhile
    if !waiting && (afStatus[4] < afStatus[5] || afStatus[6] < afStatus[7])
        ; boards or flags still to do: one sweeps up round the first job
        Actor sweeper = WorkAt(ctl, player, soldier, props, 0x000366B6, jobs[0] - 180.0, jobs[1] - 60.0, jobs[2])  ; NPCPushBroomSweep
        if sweeper
            men.Add(sweeper)
        endif
    endif
    DPLC:AmbientWorld3D.AssignNamedSoldiers(men, -1, asSite, 0, 2)
    ctl.PCrewMen = men
    ctl.PCrewProps = props
    ctl.PCrewSite = asSite
    string what = "working"
    if waiting
        what = "waiting for materials"
    endif
    DPLC:Plugin.NoteDiagnostic("Crew at " + DPLC:Plugin.RestoreName(asSite) + ": " + men.Length + " men, " + props.Length + " pieces, " + what)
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
EndFunction

Function AddJob(float[] afJobs, float[] afItems, int aiRow) global
    afJobs.Add(afItems[aiRow])
    afJobs.Add(afItems[aiRow + 1])
    afJobs.Add(afItems[aiRow + 2])
    afJobs.Add(afItems[aiRow + 3])
EndFunction

; A piece of the game's (a static, a pallet) set on the ground at (x, y), turned afAngle.
Function PlacePiece(DPLC:Controller ctl, Actor akPlayer, ObjectReference[] akProps, int aiForm, float x, float y, float z, float afAngle) global
    Form base = Game.GetFormFromFile(aiForm, "Fallout4.esm")
    if !base
        return
    endif
    ObjectReference piece = akPlayer.PlaceAtMe(base, 1, false, true)  ; out of sight until set
    if piece
        DPLC:Plugin.PlaceRefTransform(piece, x, y, z, 0.0, 0.0, afAngle)
        DPLC:Ground.Settle(piece)
        piece.EnableNoWait()
        akProps.Add(piece)
    endif
EndFunction

; One of ours at the game's work furniture aiTool set at (x, y): he works there.
Actor Function WorkAt(DPLC:Controller ctl, Actor akPlayer, ActorBase akSoldier, ObjectReference[] akProps, int aiTool, float x, float y, float z) global
    Form tool = Game.GetFormFromFile(aiTool, "Fallout4.esm")
    if !tool
        return None
    endif
    ObjectReference spot = akPlayer.PlaceAtMe(tool, 1, false, true)
    if !spot
        return None
    endif
    DPLC:Plugin.PlaceRefTransform(spot, x, y, z, 0.0, 0.0, Utility.RandomFloat(0.0, 360.0))
    DPLC:Ground.Settle(spot)
    spot.EnableNoWait()
    akProps.Add(spot)
    Actor man = spot.PlaceActorAtMe(akSoldier)
    if man
        man.MoveTo(spot)
        man.SnapIntoInteraction(spot)
    endif
    return man
EndFunction

Function HideCrew(DPLC:Controller ctl) global
    Actor[] men = ctl.PCrewMen
    int k = 0
    while k < men.Length
        if men[k]
            if !men[k].IsDead()
                DPLC:Plugin.UnregisterSoldier3D(men[k])
            endif
            men[k].DisableNoWait()
            men[k].Delete()
        endif
        k += 1
    endwhile
    ObjectReference[] props = ctl.PCrewProps
    k = 0
    while k < props.Length
        if props[k]
            props[k].DisableNoWait()
            props[k].Delete()
        endif
        k += 1
    endwhile
    ctl.PCrewMen = new Actor[0]
    ctl.PCrewProps = new ObjectReference[0]
    ctl.PCrewSite = ""
    ctl.PCrewKey = ""
EndFunction

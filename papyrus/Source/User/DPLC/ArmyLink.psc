Scriptname DPLC:ArmyLink Hidden
{Read waystation encounters. Only the locally spawned occupation group belongs to us.}

Function BeforeAdvance(DPLC:Controller ctl) global
    if !Game.IsPluginInstalled("YouAndWhatArmy2.esm")
        return
    endif
    int[] ids = new int[6]
    ids[0] = 0x6709
    ids[1] = 0x6712
    ids[2] = 0x6717
    ids[3] = 0x671C
    ids[4] = 0x6721
    ids[5] = 0x6726
    float[] centers = new float[0]
    bool unresolved = false
    int i = 0
    while i < ids.Length
        Quest q = Game.GetFormFromFile(ids[i], "YouAndWhatArmy2.esm") as Quest
        if q && q.IsRunning()
            ReferenceAlias center = q.GetAlias(10) as ReferenceAlias
            ObjectReference marker = None
            if center
                marker = center.GetReference()
            endif
            if marker
                centers.Add(marker.GetPositionX())
                centers.Add(marker.GetPositionY())
            else
                unresolved = true
            endif
        endif
        i += 1
    endwhile
    DPLC:OtherWar.SetCampDefenses(centers, unresolved)
EndFunction

Function ClearOccupiers(DPLC:Controller ctl) global
    Actor[] guards = ctl.PCampGuards
    int i = 0
    while i < guards.Length
        if guards[i]
            guards[i].DisableNoWait()
            guards[i].Delete()
        endif
        i += 1
    endwhile
    ctl.PCampGuards = new Actor[0]
    if ctl.PCampMarker
        ctl.PCampMarker.DisableNoWait()
        ctl.PCampMarker.Delete()
        ctl.PCampMarker = None
    endif
    ctl.POverrunId = ""
EndFunction

Function CheckOccupiers(DPLC:Controller ctl) global
    string id = ""
    if ctl.PTickOutdoors && Game.IsPluginInstalled("YouAndWhatArmy2.esm") && DPLC:WorldData.Me(ctl).GetWorldSpace() == Game.GetFormFromFile(0x3C, "Fallout4.esm")
        id = DPLC:OtherWar.OverrunCamp(ctl.PTickX, ctl.PTickY, 5000.0)
    endif
    if ctl.POverrunId != ""
        if id == ctl.POverrunId
            Actor[] guards = ctl.PCampGuards
            if guards.Length > 0 && DPLC:Plugin.GroupDead(guards) == guards.Length
                if DPLC:OtherWar.RetakeCamp(id)
                    Debug.Notification("Minutemen camp recovered.")
                endif
                ClearOccupiers(ctl)
            endif
            return
        endif
        ClearOccupiers(ctl)
    endif
    if id == ""
        return
    endif
    float[] at = DPLC:Plugin.NodePosition(id)
    int count = DPLC:OtherWar.CampGuards(id)
    string side = DPLC:Plugin.CheckpointFaction(id)
    if at.Length < 2 || count < 1 || side == ""
        return
    endif
    ctl.PCampMarker = DPLC:WorldData.SetMarker(ctl, None)
    if !ctl.PCampMarker
        return
    endif
    ctl.PCampMarker.SetPosition(at[0], at[1], ctl.PTickZ)
    DPLC:Ground.Settle(ctl.PCampMarker)
    ctl.PCampGuards = DPLC:MoraleAndCrowd.SpawnGroup(ctl, ctl.PCampMarker, side, count, 360.0, 300.0, 1000.0, None)
    if ctl.PCampGuards.Length != count
        ClearOccupiers(ctl)
        return
    endif
    ctl.POverrunId = id
EndFunction

Scriptname DPLC:WorldData Hidden
{Modular helper extracted from DPLC:Controller.}

Function CatchUpMentions(DPLC:Controller ctl) global
    int[] ids = DPLC:Plugin.KnowledgeBatch(ctl.PPlaceMentionNext)
    if ids.Length == 0
        ctl.PPlaceMentionNext = 0
        return
    endif
    int[] heard = new int[0]
    int i = 0
    while i < ids.Length
        TopicInfo lineInfo = Game.GetFormFromFile(ids[i], "Fallout4.esm") as TopicInfo
        if lineInfo && lineInfo.HasBeenSaid()
            heard.Add(ids[i])
        endif
        i += 1
    endwhile
    if heard.Length > 0
        DPLC:Plugin.ObserveMentions(0, heard)
    endif
    ctl.PPlaceMentionNext += ids.Length
EndFunction

Function WatchReadables(DPLC:Controller ctl) global
    int[] ids = DPLC:Plugin.KnowledgeBatch(-1)
    ObjectReference[] active = new ObjectReference[0]
    int i = 0
    while i < ids.Length
        ObjectReference noteRef = Game.GetForm(ids[i]) as ObjectReference
        if noteRef
            active.Add(noteRef)
            if ctl.PPlaceReadables.Length == 0 || ctl.PPlaceReadables.Find(noteRef) < 0
                ctl.RegisterForRemoteEvent(noteRef, "OnRead")
            endif
        endif
        i += 1
    endwhile
    i = 0
    while i < ctl.PPlaceReadables.Length
        ObjectReference oldRef = ctl.PPlaceReadables[i]
        if oldRef && (active.Length == 0 || active.Find(oldRef) < 0)
            ctl.UnregisterForRemoteEvent(oldRef, "OnRead")
        endif
        i += 1
    endwhile
    ctl.PPlaceReadables = active
EndFunction

Function ScanMapMarkers(DPLC:Controller ctl) global
    if !ctl.PScanningMarkers
        ctl.PScanningMarkers = true
        ctl.PLastMarkerScan = Utility.GetCurrentRealTime()
        ctl.CallFunctionNoWait("ScanMapMarkersNow", new Var[0])
    endif
EndFunction

Function ScanMapMarkersNow(DPLC:Controller ctl) global
    WatchReadables(ctl)
    int n = DPLC:Plugin.SiteCount()
    int start = 0
    while start < n
        int[] ids = DPLC:Plugin.SiteMarkerIds(start)
        string[] files = DPLC:Plugin.SiteMarkerFiles(start)  ; a DLC's place has its marker there
        if ids.Length == 0
            start = n
        else
            int[] seen = new int[ids.Length]
            int[] gone = new int[ids.Length]  ; off: the place moved on or is gone (holds no ground)
            int k = 0
            while k < ids.Length
                if ids[k] != 0
                    string file = "Fallout4.esm"
                    if k < files.Length && files[k] != ""
                        file = files[k]
                    endif
                    ObjectReference m = Game.GetFormFromFile(ids[k], file) as ObjectReference
                    if m && m.IsDisabled()
                        gone[k] = 1
                    elseif m && m.IsMapMarkerVisible()
                        seen[k] = 1
                    endif
                endif
                k += 1
            endwhile
            DPLC:Plugin.SetSitesSeen(start, seen)
            DPLC:Plugin.SetSitesGone(start, gone)
            ; Seen in game 2026-11-15: ArcJet, Fort Hagen and Weston were cleared and still
            ; showed their old holders. The game's cleared flag of each place's Location.
            int[] locs = DPLC:Plugin.SiteLocationIds(start)
            int[] cleared = new int[locs.Length]
            k = 0
            while k < locs.Length
                if locs[k] != 0
                    Location place = Game.GetFormFromFile(locs[k], "Fallout4.esm") as Location
                    if place && place.IsCleared()
                        cleared[k] = 1
                    endif
                endif
                k += 1
            endwhile
            DPLC:Plugin.SetSitesCleared(start, cleared)
            start += ids.Length
        endif
    endwhile
    ScanFootholds(ctl)
    ; Ironsides (IronsidesREF) dead: the player sided with the scavengers, his crew is gone
    Actor ironsides = Game.GetFormFromFile(0x099601, "Fallout4.esm") as Actor
    DPLC:Plugin.SetNativeGone("ironsides", ironsides && ironsides.IsDead())
    ; A leader of more than one place is at one of them (seen 2026-11-22: the USS
    ; Constitution's spot on the Weatherby roof, where it lands after its last voyage,
    ; held ground while the ship still lay in the harbour): where he is decides.
    int[] bosses = DPLC:Plugin.SharedBosses()
    int b = 0
    while b < bosses.Length
        Actor boss = Game.GetFormFromFile(bosses[b], "Fallout4.esm") as Actor
        bool known = boss && !boss.IsDead() && !boss.IsInInterior()
        float bx = 0.0
        float by = 0.0
        if known
            bx = boss.GetPositionX()
            by = boss.GetPositionY()
        endif
        DPLC:Plugin.SetBossAt(bosses[b], bx, by, known)
        b += 1
    endwhile
    ; Disguised sites revealed by quests: Pull the Plug (DN138) & Prep School (FFBunkerHill03)
    Quest pullPlug = Game.GetFormFromFile(0x001073CE, "Fallout4.esm") as Quest
    if pullPlug && (pullPlug.GetStageDone(700) || pullPlug.IsCompleted())
        DPLC:Plugin.RevealDisguisedSite("thicket_excavations")
    endif
    Quest prepSchool = Game.GetFormFromFile(0x0012221F, "Fallout4.esm") as Quest
    if prepSchool && (prepSchool.GetStageDone(100) || prepSchool.IsCompleted())
        DPLC:Plugin.RevealDisguisedSite("east_boston_preparatory_school")
    endif
    ctl.PScanningMarkers = false
    ; the map open meanwhile was drawn from what was known before: again, now
    if ctl.PWindowScreen == ctl.WINDOW_MAP && UI.IsMenuOpen(ctl.WINDOW_MENU)
        DPLC:CommandWindow.WindowRender(ctl)
    endif
EndFunction

Function ScanFootholds(DPLC:Controller ctl) global
    int n = DPLC:Plugin.FootholdCount()
    int start = 0
    while start < n
        int[] ids = DPLC:Plugin.FootholdEnableIds(start)
        if ids.Length == 0
            start = n
        else
            int[] on = new int[ids.Length]
            int k = 0
            while k < ids.Length
                string plugin = DPLC:Plugin.FootholdPlugin(start + k)
                if ids[k] != 0 && Game.IsPluginInstalled(plugin)
                    ObjectReference marker = Game.GetFormFromFile(ids[k], plugin) as ObjectReference
                    if marker && marker.IsEnabled() != DPLC:Plugin.FootholdOpposite(start + k)
                        on[k] = 1
                    endif
                endif
                k += 1
            endwhile
            DPLC:Plugin.SetFootholdsActive(start, on)
            start += ids.Length
        endif
    endwhile
EndFunction

Function Boot(DPLC:Controller ctl) global
    if !DPLC:Plugin.Initialize()
        Debug.Trace("DPLC: C.H.A.S.E. failed to initialize. See F4SE/DPLC.log")
        return
    endif
    ; the march package at a walk (CK part Y: the Creation Kit shows no speed for it, and it came
    ; out at a run); set in memory, so again on every load
    Package march = Game.GetFormFromFile(ctl.MARCH_PACKAGE_ID, "DPLC.esp") as Package
    if march
        int was = DPLC:Plugin.SetPackageSpeed(march, ctl.MARCH_SPEED)
        DPLC:Plugin.NoteDiagnostic("March package speed " + was + " -> " + ctl.MARCH_SPEED)
    endif
    ctl.RegisterForRemoteEvent(Me(ctl), "OnLocationChange")  ; lairs, see below
    ctl.PScanningMarkers = false  ; a scan saved half done
    ScanMapMarkers(ctl)
    NoteMods(ctl)
    CheckModGates(ctl)
    DPLC:SettlementWar.RefreshOccupiedEx(ctl, true)  ; map marker names are not saved by the game: all of them
    if ctl.POccupiedNode == ""
        DPLC:SettlementWar.ReleaseSettlement(ctl)  ; settlers or turrets left locked up by a fight cut short
    endif
    ctl.PSweepDiagDone = false  ; log a waiting lair again after each load
    ctl.PDefendRescan = true
    if ctl.PDefendNode != "" && !ctl.PDefendEngaged && DPLC:Plugin.SettlementUnderAttack(ctl.PDefendNode)
        string node = ctl.PDefendNode
        DPLC:SettlementWar.StartDefense(ctl, node, NodeLocation(ctl, node))  ; aliases are empty after a quest restart
    endif
    ClearSpawned(ctl)
    ScanFootholds(ctl)
    ctl.PLastRadioCueTime = -100.0
    ctl.PLastPostFlareTime = -100.0
    ctl.PArtillerySeeded = false
    UpdateRecruitmentEx(ctl, true)  ; owned settlements are not saved: known before any holotape order
    ctl.PTicksToRecruit = ctl.RECRUIT_EVERY_TICKS
    DPLC:HolotapeUI.GiveHolotape(ctl)
    DPLC:CommandWindow.WindowSetup(ctl)  ; custom menus and key registrations are not saved
    ctl.StartTimer(ctl.TickSeconds, ctl.TickTimer)
EndFunction

; Everything the mod placed in the world, taken away (each comes back on the next tick where
; it belongs): on every load, and before the quest restarts for an update, while the
; script still holds the lists of what it placed.
Function ClearSpawned(DPLC:Controller ctl) global
    DPLC:ArmyLink.ClearOccupiers(ctl)
    DPLC:Checkpoints3D.ClearCheckpointSet(ctl)  ; a set left from before the save; the next tick places it again
    DPLC:DistantFX.ClearDistantBattle(ctl)
    DPLC:DistantFX.ClearBallisticMarkers(ctl)
    DPLC:Battle3D.EndBattle3D(ctl, true)  ; a 3D battle ends with the load (the simulation fights on)
    if ctl.PZoneDefendOn  ; a sector's defense in 3D: its attackers go, and they wait for him again
        DPLC:Plugin.LeaveZoneDefense(ctl.PZoneDefendZone, -1.0)
        DPLC:SettlementWar.EndZoneDefense(ctl)
    endif
    DPLC:Battle3D.ClearFallBackGoals(ctl)
    DPLC:AmbientWorld3D.HideHeld(ctl)
    DPLC:Debug.ClearCampPreview(ctl)
    DPLC:AmbientWorld3D.RestoreAllFlags(ctl)
    DPLC:AmbientWorld3D.HideInteriorPost(ctl)
    DPLC:Battle3D.HideLyingLow(ctl)
    DPLC:AmbientWorld3D.HideCamp(ctl)
    if ctl.PAgentActor
        DPLC:Plugin.UnregisterAgent3D(ctl.PAgentActor)
        ctl.PAgentActor.Delete()
        ctl.PAgentActor = None
        ctl.PAgentZone = ""
    endif
    DPLC:AmbientWorld3D.AgentMarker(ctl, None)
    if ctl.PAgentMoveGoal
        ctl.PAgentMoveGoal.Delete()
        ctl.PAgentMoveGoal = None
    endif
    ctl.PAgentNextMoveAt = 0.0
    DPLC:SettlementWar.LowerBarricade(ctl)
    DPLC:AmbientWorld3D.HideMarchers(ctl)
    DPLC:Restore3D.HideCrew(ctl)
    ctl.PStatusPath = ""  ; the HUD bar is not in a loaded game: loaded again when needed
    ctl.PStatusText = ""
    ctl.PStatusLoading = false
    int h = 0
    while ctl.PHandOver && h < ctl.PHandOver.Length
        if ctl.PHandOver[h]
            if !ctl.PHandOver[h].IsDead()
                DPLC:Plugin.UnregisterSoldier3D(ctl.PHandOver[h])
            endif
            ctl.PHandOver[h].Delete()
        endif
        h += 1
    endwhile
    ctl.PHandOver = new Actor[0]
    DPLC:Battle3D.ClearDead3D(ctl, Me(ctl))
EndFunction

Function CheckModGates(DPLC:Controller ctl) global
    int count = DPLC:Plugin.ModGateCount()
    int i = 0
    while i < count
        string file = DPLC:Plugin.ModGateFile(i)
        int id = DPLC:Plugin.ModGateID(i)
        bool present = false
        if file != "" && Game.IsPluginInstalled(file)
            present = id == 0 || Game.GetFormFromFile(id, file) != None
        endif
        DPLC:Plugin.NoteDiagnostic("Mod gate " + i + ": " + file + " installed " + Game.IsPluginInstalled(file) + ", present " + present)
        DPLC:Plugin.SetModGate(i, present)
        i += 1
    endwhile
EndFunction

; Whether the player was told of this mod on an earlier load.
bool Function ModTold(DPLC:Controller ctl, string asName) global
    return ctl.PModsTold != "" && DPLC:OtherWar.HasWord(ctl.PModsTold, asName)
EndFunction

Function NoteMods(DPLC:Controller ctl) global
    string[] plugins = new string[5]
    plugins[0] = "Unofficial Fallout 4 Patch.esp"
    plugins[1] = "W.A.T.Minutemen.esp"
    plugins[2] = "WeAreTheMinutemen.esp"
    plugins[3] = "YouAndWhatArmy2.esm"
    plugins[4] = "SS2.esm"
    ; those DPLC does something of its own with, as the player is told ("" not told)
    string[] names = new string[5]
    names[1] = "We Are The Minutemen"
    names[2] = "We Are The Minutemen"
    names[3] = "You and What Army 2"
    names[4] = "Sim Settlements 2"
    string found = ""
    int i = 0
    while i < plugins.Length
        if Game.IsPluginInstalled(plugins[i])
            DPLC:Plugin.NoteMod(plugins[i])
            if names[i] != ""
                found += "|" + names[i]
                if !ModTold(ctl, names[i])
                    DPLC:Events.Note("Found " + names[i] + ": its patch is on.")
                endif
            endif
        endif
        i += 1
    endwhile
    ctl.PModsTold = found + "|"  ; told once, again only after it was taken out and put back
EndFunction

int Function FillDestinationSlots(DPLC:Controller ctl, string asOrigin) global
    int count = DPLC:Plugin.DestinationCount(asOrigin)
    if count > ctl.DEST_SLOTS
        count = ctl.DEST_SLOTS
    endif
    int missing = 0
    int i = 0
    while i < ctl.DEST_SLOTS
        LocationAlias slot = ctl.GetAlias(ctl.DEST_SLOT_FIRST_ALIAS + i) as LocationAlias
        Location loc = None
        if i < count
            loc = NodeLocation(ctl, DPLC:Plugin.DestinationAt(asOrigin, i))
        endif
        if !slot
            if i < count
                missing += 1
            endif
        elseif loc
            slot.ForceLocationTo(loc)
            if !DPLC:Plugin.SetAliasText(ctl, ctl.DEST_SLOT_FIRST_ALIAS + i, loc)
                missing += 1
            endif
        else
            slot.Clear()
            DPLC:Plugin.SetAliasText(ctl, ctl.DEST_SLOT_FIRST_ALIAS + i, None)
            if i < count
                missing += 1
            endif
        endif
        i += 1
    endwhile
    if missing > 0
        Debug.Trace("DPLC: " + missing + " of " + count + " destination names could not be set (origin " + asOrigin + ")")
        Debug.Notification("DPLC: " + missing + " destination names missing. See log.")
    endif
    return count
EndFunction

Function SetChosenDestination(DPLC:Controller ctl, string asNode) global
    LocationAlias chosen = ctl.GetAlias(ctl.DEST_CHOSEN_ALIAS) as LocationAlias
    if !chosen
        return
    endif
    Location loc = NodeLocation(ctl, asNode)
    if loc
        chosen.ForceLocationTo(loc)
    else
        chosen.Clear()
    endif
    DPLC:Plugin.SetAliasText(ctl, ctl.DEST_CHOSEN_ALIAS, loc)
EndFunction

Location Function NodeLocation(DPLC:Controller ctl, string asNode) global
    string file = DPLC:Plugin.NodeLocationFile(asNode)
    if file == ""
        return None
    endif
    return Game.GetFormFromFile(DPLC:Plugin.NodeLocationID(asNode), file) as Location
EndFunction

ObjectReference Function NodeRef(DPLC:Controller ctl, string asNode) global
    string file = DPLC:Plugin.NodeFormFile(asNode)
    if file == ""
        return None
    endif
    return Game.GetFormFromFile(DPLC:Plugin.NodeFormID(asNode), file) as ObjectReference
EndFunction

Function GiveToNode(DPLC:Controller ctl, string asNode, Form[] akItems, int[] aiCounts) global
    ObjectReference target = NodeRef(ctl, asNode)
    if !target
        Debug.Trace("DPLC: node " + asNode + " has no container/workshop form; cargo dropped")
        Debug.Notification("DPLC: no workbench for " + DPLC:Plugin.NodeName(asNode) + "; cargo lost.")
        return
    endif
    int j = 0
    while j < akItems.Length && j < aiCounts.Length
        if akItems[j] && aiCounts[j] > 0
            target.AddItem(akItems[j], aiCounts[j], true)
        endif
        j += 1
    endwhile
EndFunction

Actor Function Me(DPLC:Controller ctl) global
    if !ctl.PThePlayer
        ctl.PThePlayer = Game.GetPlayer()
    endif
    return ctl.PThePlayer
EndFunction

Function ReadPlayerSpot(DPLC:Controller ctl) global
    float[] spot = DPLC:Plugin.PlayerSpot()
    if spot.Length >= 4
        ctl.PTickX = spot[0]
        ctl.PTickY = spot[1]
        ctl.PTickZ = spot[2]
        if spot.Length >= 7
            ctl.PMapX = spot[5]
            ctl.PMapY = spot[6]
        else
            ctl.PMapX = spot[0]
            ctl.PMapY = spot[1]
        endif
        bool nowOut = spot[3] > 0.5
        if nowOut != ctl.PTickOutdoors
            ctl.PZoneSweepTicks = 0
        endif
        ctl.PTickOutdoors = nowOut
        if spot.Length >= 5
            int seq = spot[4] as int
            if seq != ctl.PTickLocSeq
                ctl.PZoneSweepTicks = 0
            endif
            ctl.PTickLocSeq = seq
        endif
    endif
EndFunction

float Function PlayerDist(DPLC:Controller ctl, float afX, float afY) global
    float dx = ctl.PTickX - afX
    float dy = ctl.PTickY - afY
    return Math.Sqrt(dx * dx + dy * dy)
EndFunction

float Function FlatDistance(DPLC:Controller ctl, ObjectReference akRef, float afX, float afY) global
    float dx = akRef.GetPositionX() - afX
    float dy = akRef.GetPositionY() - afY
    return Math.Sqrt(dx * dx + dy * dy)
EndFunction

ObjectReference Function SetMarker(DPLC:Controller ctl, ObjectReference akMarker) global
    ObjectReference anchor = Game.GetFormFromFile(ctl.WorldAnchorID, "Fallout4.esm") as ObjectReference
    if !anchor
        return None
    endif
    if akMarker
        akMarker.MoveTo(anchor)
        return akMarker
    endif
    return anchor.PlaceAtMe(ctl.XMarkerHeading, 1, true)
EndFunction

Function UpdateRecruitment(DPLC:Controller ctl) global
    UpdateRecruitmentEx(ctl, false)
EndFunction

; abAll: the quests and factions read at once, before going on (after a load).
Function UpdateRecruitmentEx(DPLC:Controller ctl, bool abAll) global
    ; Owned settlements also feed troops nearby (supply, round 5), and defend
    ; themselves with their Defense rating and settlers when attacked.
    ; Seen 2026-11-27: 250-350 ms each minute with the settlements read natively: each
    ; quest asked (IsCompleted, IsRunning, GetStageDone, a faction's standing) waits for a
    ; frame, some twenty a call, and the tick waited for all of them. They are read on a
    ; call of their own now (UpdateQuestStates, started without waiting for it) and kept in
    ; the DLL; this call uses what the last one found (about a minute old: a quest just
    ; done counts a minute later than before). At once when not known yet (after a load)
    ; or when asked (abAll).
    if abAll || DPLC:Plugin.MemoInt("recruit.general", -1) < 0
        UpdateQuestStates(ctl)
        DPLC:Plugin.MemoDue("recruit.quests", 0.0)  ; stamped: the next one in the background
    elseif DPLC:Plugin.MemoDue("recruit.quests", 30.0)  ; (calls on following ticks while waiting or sleeping: once)
        Var[] args = new Var[1]
        args[0] = ctl
        Utility.CallGlobalFunctionNoWait("DPLC:WorldData", "UpdateQuestStates", args)
    endif
    bool guns = DPLC:Plugin.MemoInt("recruit.guns", 0) == 1
    int ownedCount = DPLC:Plugin.SyncWorkshopsNative(guns)
    if ownedCount >= 0
        if !guns
            DPLC:Plugin.SetArtilleryBatteries(new string[0])
            ctl.PArtillerySeeded = false
        else
            ctl.PArtillerySeeded = true
        endif
    else
        string[] owned = new string[0]
        ; Each rating read waits for a frame; seen 2026-11-19 at 5 x 24 settlements a minute
        ; (minute ticks of 1.3 s, worst 8.5 s): defense, settlers, happiness, and artillery
        ; change slowly, so a third of the settlements are sampled each minute after initial boot.
        bool seedArtillery = guns && !ctl.PArtillerySeeded
        int turn = ((Utility.GetCurrentGameTime() * 1440.0) as int) % 3
        ; The rating actor values come from the game's WorkshopParent quest script, one of the
        ; busiest scripts in the game: every property read there is a call that may wait for
        ; it (seen 2026-11-20: minute ticks of 0.8-1.6 s). Read once, not per settlement.
        WorkshopParentScript wp = None
        ActorValue avSafety = None
        ActorValue avSettlers = None
        ActorValue avHappy = None
        ActorValue avGuns = None
        ActorValue avGunsDamaged = None
        int count = DPLC:Plugin.DestinationCount("")  ; "" = every settlement node
        int i = 0
        while i < count
            string node = DPLC:Plugin.DestinationAt("", i)
            WorkshopScript ws = NodeRef(ctl, node) as WorkshopScript
            if ws && ws.OwnedByPlayer
                owned.Add(node)
                if !wp
                    wp = ws.WorkshopParent
                    if wp
                        WorkshopDataScript:WorkshopRatingKeyword[] ratings = wp.WorkshopRatings
                        avSafety = ratings[wp.WorkshopRatingSafety].resourceValue
                        avSettlers = ratings[wp.WorkshopRatingPopulation].resourceValue
                        avHappy = ratings[wp.WorkshopRatingHappiness].resourceValue
                        avGuns = ratings[wp.WorkshopRatingArtillery].resourceValue
                        avGunsDamaged = ratings[wp.WorkshopRatingDamageArtillery].resourceValue
                    endif
                endif
                if avSafety
                    if i % 3 == turn
                        DPLC:Plugin.SetSettlementDefense(node, ws.GetValue(avSafety), ws.GetValue(avSettlers))
                        DPLC:Plugin.SetSettlementHappiness(node, ws.GetValue(avHappy))
                    endif
                    if guns && (seedArtillery || i % 3 == turn)
                        DPLC:Plugin.SetSettlementArtillery(node, ws.GetValue(avGuns) - ws.GetValue(avGunsDamaged) > 0.0)
                    endif
                endif
            endif
            i += 1
        endwhile
        DPLC:Plugin.SetOwnedSettlements(owned)
        ownedCount = owned.Length
        if !guns
            DPLC:Plugin.SetArtilleryBatteries(new string[0])
            ctl.PArtillerySeeded = false
        elseif seedArtillery
            ctl.PArtillerySeeded = true
        endif
    endif

    int settlements = 0
    float bonus = 0.0
    if DPLC:Plugin.MemoInt("recruit.general", 0) == 1
        settlements = ownedCount
        if guns  ; Old Guns done (read above)
            bonus += 0.5
        endif
        if ctl.PDefendCastleDone  ; (set by UpdateQuestStates)
            bonus += 0.5
        endif
    endif
    DPLC:Plugin.SetRecruitment(settlements, bonus)
EndFunction

; The quests and factions recruiting and the war read from the game (each ask waits for a
; frame): Old Guns, General, the Castle, the synths, the factions' standings. Kept in the
; DLL (recruit.guns, recruit.general) for UpdateRecruitment; run on a call of its own once
; a minute (CallGlobalFunctionNoWait), at once after a load.
Function UpdateQuestStates(DPLC:Controller ctl) global
    bool guns = QuestDone(ctl, ctl.MIN03_OLD_GUNS)
    bool general = IsGeneral(ctl)
    if general && !ctl.PDefendCastleDone && QuestDone(ctl, ctl.MINDEFENDCASTLE_DEFEND_THE_CASTLE)
        ctl.PDefendCastleDone = true
    endif
    DPLC:Plugin.SetMemoInt("recruit.guns", guns as int)
    DPLC:Plugin.SetMemoInt("recruit.general", general as int)
    DPLC:Plugin.SetSynthProduction(QuestDone(ctl, ctl.INST308_NUCLEAR_FAMILY) && !InstituteDestroyed(ctl))
    DPLC:Plugin.SetArtillery(guns)
    DPLC:SettlementWar.UpdateShells(ctl)
    UpdateFactions(ctl)
EndFunction

Function UpdateFactions(DPLC:Controller ctl) global
    int bos = ctl.STANDING_ABSENT
    ; Seen 2026-11-21: the Prydwen was down but its quest not yet completed, and the
    ; Brotherhood's places stayed coloured. The wreck's enable marker is on once it fell.
    ObjectReference wreck = Game.GetFormFromFile(0x00184716, "Fallout4.esm") as ObjectReference  ; PrydwenCrashEnableMarker
    if (wreck && !wreck.IsDisabled()) || QuestDone(ctl, ctl.INST307_AIRSHIP_DOWN) || QuestDone(ctl, ctl.RR303_ROCKETS_RED_GLARE) || QuestDone(ctl, ctl.MINDESTBOS_WITH_OUR_POWERS_COMBINED)
        bos = ctl.STANDING_DESTROYED
    elseif QuestStarted(ctl, ctl.BOS201_SHADOW_OF_STEEL)
        bos = Standing(ctl, ctl.BOS_FACTION)
    endif
    DPLC:Plugin.SetFactionStanding("brotherhood", bos)

    int railroad = ctl.STANDING_ABSENT
    if QuestDone(ctl, ctl.INST306_END_OF_THE_LINE) || QuestDone(ctl, ctl.BOS302B_TACTICAL_THINKING)
        railroad = ctl.STANDING_DESTROYED
    elseif QuestDone(ctl, ctl.RR101_ROAD_TO_FREEDOM)
        railroad = Standing(ctl, ctl.RAILROAD_FACTION)
    endif
    DPLC:Plugin.SetFactionStanding("railroad", railroad)

    ; The Institute counts once the player has been there (Institutionalized): no
    ; synth raids on a new player who has never heard of it.
    int institute = ctl.STANDING_ABSENT
    if InstituteDestroyed(ctl)
        institute = ctl.STANDING_DESTROYED
    elseif QuestDone(ctl, ctl.MQ207_INSTITUTIONALIZED)
        institute = Standing(ctl, ctl.INSTITUTE_FACTION)
    endif
    DPLC:Plugin.SetFactionStanding("institute", institute)
EndFunction

bool Function InstituteDestroyed(DPLC:Controller ctl) global
    return QuestDone(ctl, ctl.MQ302BOS_NUCLEAR_OPTION) || QuestDone(ctl, ctl.MQ302MIN_NUCLEAR_OPTION) || QuestDone(ctl, ctl.MQ302RR_NUCLEAR_OPTION)
EndFunction

int Function Standing(DPLC:Controller ctl, int aiFaction) global
    Faction f = Game.GetFormFromFile(aiFaction, "Fallout4.esm") as Faction
    if !f
        return ctl.STANDING_ABSENT
    elseif f.IsPlayerEnemy()
        return ctl.STANDING_HOSTILE
    elseif Me(ctl).IsInFaction(f)
        return ctl.STANDING_FRIENDLY
    endif
    return ctl.STANDING_NEUTRAL
EndFunction

bool Function QuestStarted(DPLC:Controller ctl, int aiFormID) global
    Quest q = Game.GetFormFromFile(aiFormID, "Fallout4.esm") as Quest
    return q && (q.IsRunning() || q.IsCompleted())
EndFunction

bool Function IsGeneral(DPLC:Controller ctl) global
    Quest q = Game.GetFormFromFile(ctl.MIN02_TAKING_INDEPENDENCE, "Fallout4.esm") as Quest
    return q && q.GetStageDone(ctl.MIN02_GENERAL_STAGE)
EndFunction

bool Function QuestDone(DPLC:Controller ctl, int aiFormID) global
    Quest q = Game.GetFormFromFile(aiFormID, "Fallout4.esm") as Quest
    return q && q.IsCompleted()
EndFunction

string Function LairAtLocation(DPLC:Controller ctl, Location akLoc) global
    int count = DPLC:Plugin.LairCount()
    int i = 0
    while i < count
        string lair = DPLC:Plugin.LairAt(i)
        if NodeLocation(ctl, lair) == akLoc
            return lair
        endif
        i += 1
    endwhile
    return ""
EndFunction

Form[] Function FormsOf(DPLC:Controller ctl, int[] aiIDs) global
    Form[] out = new Form[0]
    int k = 0
    while k < aiIDs.Length
        out.Add(Game.GetForm(aiIDs[k]))
        k += 1
    endwhile
    return out
EndFunction

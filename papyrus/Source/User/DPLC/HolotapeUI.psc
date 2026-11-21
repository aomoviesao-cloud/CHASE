Scriptname DPLC:HolotapeUI Hidden
{Modular helper extracted from DPLC:Controller.}

Function HoloRun(DPLC:Controller ctl, int aiPage, int aiItem) global
    DPLC:WorldData.ReadPlayerSpot(ctl)  ; the menus use the player's position too
    ; The holotape's menus open the command window at their tab (2026-11-21: everything
    ; is in the window; the message boxes below only if the window does not load).
    if aiPage == 1 || aiPage == 5
        DPLC:CommandWindow.OpenWindow(ctl, ctl.WINDOW_ORDER)
        return
    elseif aiPage == 2 || aiPage == 6
        DPLC:CommandWindow.OpenWindow(ctl, ctl.WINDOW_BATTLES)
        return
    endif
    int screen = -1
    int id = aiItem
    if aiPage == 3
        id += 39
    elseif aiPage == 4
        id += 49
    endif
    ; the holotape as a launcher (CK part R): Command window (the tab used last), War map
    if aiPage == 0 && aiItem == 1
        DPLC:CommandWindow.OpenWindow(ctl, ctl.PWindowScreen)
        return
    elseif aiPage == 0 && aiItem == 2
        DPLC:CommandWindow.OpenWindow(ctl, ctl.WINDOW_MAP)
        return
    endif
    if aiPage == 0 && aiItem == 6
        screen = ctl.WINDOW_GARRISONS
    elseif aiPage == 7
        screen = ctl.WINDOW_COMMAND
        if aiItem >= 1 && aiItem <= 3  ; the morning report, named soldiers, army: Reports
            screen = ctl.WINDOW_REPORTS
            ctl.PReportKind = aiItem - 1
            ctl.PReportPage = 0
        elseif aiItem == 5
            screen = ctl.WINDOW_GARRISONS
        endif
    elseif aiPage == 3 && id >= 40 && id <= 45
        screen = ctl.WINDOW_REPORTS
        int[] kinds = new int[6]  ; sectors, battles, threat, convoys, chokepoints, statistics
        kinds[0] = 3
        kinds[1] = 4
        kinds[2] = 5
        kinds[3] = 6
        kinds[4] = 7
        kinds[5] = 8
        ctl.PReportKind = kinds[id - 40]
        ctl.PReportPage = 0
    elseif (aiPage == 0 && aiItem == 4) || (aiPage == 4 && id >= 50 && id <= 55)
        screen = ctl.WINDOW_POSTS
        if aiPage == 0
            ctl.PPostsPick = 2  ; a post where I stand
        elseif id == 53 || id == 54
            ctl.PPostsPick = 1  ; our posts
        endif
    endif
    if screen >= 0
        ctl.PHoloPageNow = aiPage
        ctl.PHoloItemNow = aiItem
        DPLC:CommandWindow.OpenWindow(ctl, screen)
        return
    endif
    HoloRunBoxes(ctl, aiPage, aiItem)
EndFunction

; The holotape's own message boxes (before the window had every page, and when it
; does not load).
Function HoloRunBoxes(DPLC:Controller ctl, int aiPage, int aiItem) global
    int id = aiItem
    if aiPage == 3
        id += 39
    elseif aiPage == 4
        id += 49
    elseif aiPage == 7
        HoloCommandPage(ctl, aiItem)  ; CK part K: spies, front commander, reports
        return
    endif
    if aiPage == 0 && aiItem == 6
        HoloGarrisons(ctl)
        return
    endif
    ; 4 checkpoint here; 10-12 kind; 13 next target; 14 next plan; 15-19 troops;
    ; 20 send; 21 clear marker; 22 kind enemy post; 23 kind feint; 30 next battle;
    ; 31 next plan; 32 send plan; 33 retreat; 34-36 commander; 40-45 reports;
    ; 50 next site; 51 build; 52 automatic; 53 next own post; 54 blow it up.
    if id == 4
        HoloCheckpointHere(ctl)  ; 2026-11-12: anywhere on a road
    elseif id == 55
        HoloNextTier(ctl)        ; Checkpoints item 6 (CK part O)
    elseif id >= 10 && id <= 12
        HoloSetKind(ctl, id - 10)
    elseif id == 22
        HoloSetKind(ctl, ctl.ORDER_POST)
    elseif id == 23
        HoloSetKind(ctl, ctl.ORDER_DIVERSION)
    elseif id == 53
        HoloNextOwnPost(ctl)
    elseif id == 54
        HoloScuttle(ctl)
    elseif id == 13
        HoloNextTarget(ctl)
    elseif id == 14
        HoloNextPlan(ctl)
    elseif id == 15
        HoloSetTroops(ctl, 5)
    elseif id == 16
        HoloSetTroops(ctl, 10)
    elseif id == 17
        HoloSetTroops(ctl, 20)
    elseif id == 18
        HoloSetTroops(ctl, -1)
    elseif id == 19
        HoloSetTroops(ctl, -2)
    elseif id == 20
        HoloSend(ctl)
    elseif id == 21
        HoloClearMarker(ctl)
    elseif id == 30
        HoloNextBattle(ctl)
    elseif id == 31
        HoloNextBattlePlan(ctl)
    elseif id == 32
        HoloSendBattlePlan(ctl)
    elseif id == 33
        HoloRetreat(ctl)
    elseif id >= 34 && id <= 36
        ctl.PCommanderNow = id - 34
        DPLC:Terminal.SetCommander(ctl.PCommanderNow)
        Debug.MessageBox("C.H.A.S.E.: field commander set.")
    elseif id == 40
        DPLC:Terminal.ShowSectors()
    elseif id == 41
        DPLC:Terminal.ShowBattles()
    elseif id == 42
        DPLC:Terminal.ShowThreat()
    elseif id == 43
        DPLC:Terminal.ShowConvoys()
    elseif id == 44
        DPLC:Terminal.ShowChokepoints()
    elseif id == 45
        DPLC:Terminal.ShowStats()
    elseif id == 50
        HoloNextSite(ctl)
    elseif id == 51
        HoloBuildSite(ctl)
    elseif id == 52
        HoloToggleAutoCheckpoints(ctl)
    endif
EndFunction

Function HoloOrderPage(DPLC:Controller ctl, int aiItem) global
    if aiItem >= 1 && aiItem <= 3
        HoloSetKind(ctl, aiItem - 1)
        return
    elseif aiItem == 4
        HoloSetKind(ctl, ctl.ORDER_POST)
        return
    elseif aiItem == 5
        HoloSetKind(ctl, ctl.ORDER_DIVERSION)
        return
    elseif aiItem == 6 || aiItem == 7
        HoloStepTarget(ctl, aiItem * 2 - 13)  ; 6 -> -1, 7 -> +1
        return
    elseif aiItem == 8 || aiItem == 9
        HoloStepPlan(ctl, aiItem * 2 - 17)  ; 8 -> -1, 9 -> +1
        return
    elseif aiItem == 10
        HoloNextCommander(ctl)
    elseif aiItem == 11
        HoloStepTroops(ctl, -5)
    elseif aiItem == 12
        HoloStepTroops(ctl, 5)
    elseif aiItem == 13
        ctl.POrderTroops = -2
    elseif aiItem == 14
        HoloSend(ctl)
        return
    elseif aiItem == 16
        HoloClearMarker(ctl)
        Debug.MessageBox("C.H.A.S.E.: target marker cleared.")
        return
    endif
    ShowOrder(ctl)
EndFunction

Function HoloBattlePage(DPLC:Controller ctl, int aiItem) global
    if aiItem == 1 || aiItem == 2
        HoloStepBattle(ctl, aiItem * 2 - 3)  ; 1 -> -1, 2 -> +1
        return
    endif
    int battle = OrderBattle(ctl)
    if battle <= 0
        ctl.POrderBattleIndex = -1
        ShowMarches(ctl)
        return
    endif
    string note = ""
    if aiItem == 3 || aiItem == 4
        int[] anyPlan  ; None: every plan
        ctl.POrderBattlePlan = StepInList(ctl, anyPlan, ctl.POrderBattlePlan, aiItem * 2 - 7, ctl.PLAN_COUNT)
    elseif aiItem == 5
        note = DPLC:Battle3D.SendBattlePlan(ctl, battle, ctl.POrderBattlePlan)
    elseif aiItem == 6
        note = DPLC:Battle3D.SendReinforcements(ctl, battle)
    elseif aiItem == 7
        HoloNextCommander(ctl)
    elseif aiItem == 8
        note = DPLC:Battle3D.SendRetreat(ctl, battle)
    endif
    ShowBattle(ctl, battle, note)
EndFunction

int Function StepInList(DPLC:Controller ctl, int[] aiList, int aiValue, int aiStep, int aiCount) global
    if !aiList || aiList.Length == 0
        int v = (aiValue + aiStep) % aiCount
        if v < 0
            v += aiCount
        endif
        return v
    endif
    int i = aiList.Find(aiValue)
    if i < 0
        return aiList[0]
    endif
    i = (i + aiStep) % aiList.Length
    if i < 0
        i += aiList.Length
    endif
    return aiList[i]
EndFunction

Function RefreshOrderTargets(DPLC:Controller ctl) global
    string keep = OrderTarget(ctl)
    Actor player = DPLC:WorldData.Me(ctl)
    ctl.POrderTargetIds = DPLC:Plugin.OrderTargets(ctl.POrderKind, ctl.PTickX, ctl.PTickY)
    ctl.POrderIndex = 0
    if keep != "" && ctl.POrderTargetIds
        int i = ctl.POrderTargetIds.Find(keep)
        if i >= 0
            ctl.POrderIndex = i
        endif
    endif
EndFunction

Function HoloStepTarget(DPLC:Controller ctl, int aiStep) global
    RefreshOrderTargets(ctl)
    if ctl.POrderTargetIds && ctl.POrderTargetIds.Length > 0
        ctl.POrderIndex = (ctl.POrderIndex + aiStep) % ctl.POrderTargetIds.Length
        if ctl.POrderIndex < 0
            ctl.POrderIndex += ctl.POrderTargetIds.Length
        endif
    endif
    MarkOrderTarget(ctl)
    ShowOrder(ctl)
EndFunction

Function HoloStepPlan(DPLC:Controller ctl, int aiStep) global
    ctl.POrderPlan = StepInList(ctl, DPLC:Plugin.OrderPlans(ctl.POrderKind), ctl.POrderPlan, aiStep, ctl.PLAN_COUNT)
    ShowOrder(ctl)
EndFunction

Function HoloStepTroops(DPLC:Controller ctl, int aiDelta) global
    float pool = DPLC:Plugin.Manpower()
    int n = (OrderTroopCount(ctl) as int) + aiDelta
    if n < 0
        n = 0
    elseif n > (pool as int)
        n = pool as int
    endif
    ctl.POrderTroops = n
EndFunction

Function HoloNextCommander(DPLC:Controller ctl) global
    ctl.PCommanderNow = (ctl.PCommanderNow + 1) % 3
    DPLC:Plugin.SetFieldCommander(ctl.PCommanderNow)
EndFunction

string Function CommanderName(DPLC:Controller ctl) global
    if ctl.PCommanderNow == 1
        return "Preston Garvey"
    elseif ctl.PCommanderNow == 2
        return "Ronnie Shaw"
    endif
    return "none"
EndFunction

Function HoloStepBattle(DPLC:Controller ctl, int aiStep) global
    int[] ids = DPLC:Plugin.BattleIds()
    if ids.Length == 0
        ctl.POrderBattleIndex = -1
        ShowMarches(ctl)
        return
    endif
    if ctl.POrderBattleIndex < 0 || ctl.POrderBattleIndex >= ids.Length
        ctl.POrderBattleIndex = 0
    else
        ctl.POrderBattleIndex = (ctl.POrderBattleIndex + aiStep) % ids.Length
        if ctl.POrderBattleIndex < 0
            ctl.POrderBattleIndex += ids.Length
        endif
    endif
    int battle = ids[ctl.POrderBattleIndex]
    float[] info = DPLC:Plugin.BattlePlanInfo(battle)
    if info.Length >= 1
        ctl.POrderBattlePlan = info[0] as int  ; start from the plan it uses now
    endif
    MarkBattle(ctl, battle)
    ShowBattle(ctl, battle, "")
EndFunction

Function MarkBattle(DPLC:Controller ctl, int aiBattle) global
    string place = DPLC:Plugin.BattlePlace(aiBattle)
    Location loc = DPLC:WorldData.NodeLocation(ctl, place)
    if !loc
        loc = ZoneNameLocation(ctl, DPLC:Plugin.BattleZone(aiBattle))
    endif
    ObjectReference ref = DPLC:WorldData.NodeRef(ctl, place)
    if !ref
        ref = PlaceOrderMarker(ctl, DPLC:Plugin.BattlePosition(aiBattle))
    endif
    ShowMarker(ctl, ref, loc)
    RefreshOrderObjective(ctl)
EndFunction

Function HoloGarrisons(DPLC:Controller ctl) global
    if !ctl.DPLC_GarrisonMenu
        Debug.MessageBox("C.H.A.S.E.: the garrison menu is missing from DPLC.esp.")
        return
    endif
    bool done = false
    while !done
        string[] places = DPLC:Plugin.GarrisonPlaces()
        if places.Length == 0
            Debug.MessageBox("C.H.A.S.E.: no sector or settlement of ours can hold soldiers.")
            return
        endif
        if ctl.PGarrisonIndex >= places.Length
            ctl.PGarrisonIndex = 0
        endif
        string id = places[ctl.PGarrisonIndex]
        bool sector = ctl.PGarrisonIndex < DPLC:Plugin.GarrisonSectorCount()
        int zone = -1
        Location loc = None
        float stationed = 0.0
        if sector
            zone = DPLC:Plugin.FindZone(id)
            loc = ZoneNameLocation(ctl, zone)
            stationed = DPLC:Plugin.ZoneGarrison(zone)
        else
            loc = DPLC:WorldData.NodeLocation(ctl, id)
            stationed = DPLC:Plugin.SettlementGarrison(id)
        endif
        LocationAlias where = ctl.GetAlias(ctl.ORDER_LOCATION_ALIAS) as LocationAlias
        if where && loc
            where.ForceLocationTo(loc)
        endif
        DPLC:Plugin.SetAliasText(ctl, ctl.ORDER_LOCATION_ALIAS, loc)
        int pick = ctl.DPLC_GarrisonMenu.Show(stationed, DPLC:Plugin.Manpower())
        float move = 0.0
        if pick == 0
            move = -10.0
        elseif pick == 1
            move = -1.0
        elseif pick == 2
            move = 1.0
        elseif pick == 3
            move = 10.0
        elseif pick == 4
            move = Math.Floor(DPLC:Plugin.Manpower())
        elseif pick == 5
            move = -stationed
        elseif pick == 6
            ctl.PGarrisonIndex = (ctl.PGarrisonIndex + 1) % places.Length
        else
            done = true
        endif
        if move != 0.0
            if sector
                DPLC:Plugin.AssignGarrison(zone, move)
            else
                DPLC:Plugin.AssignSettlementGarrison(id, move)
            endif
        endif
    endwhile
EndFunction

Function HoloCommandPage(DPLC:Controller ctl, int aiItem) global
    if aiItem == 1
        Debug.MessageBox(DPLC:Plugin.DailyReportText())
    elseif aiItem == 2
        Debug.MessageBox(DPLC:Plugin.RosterReportText())
    elseif aiItem == 3
        float[] n = DPLC:Plugin.ArmyNumbers()
        if n.Length >= 6
            Debug.MessageBox("ARMY AND ARSENAL\nArmy: " + (n[0] as int) + " Minutemen\nReserve: " + (n[1] as int) + " of " + (n[2] as int) + "\nWeapon kits: " + (n[3] as int) + " (" + ((n[5] * 100.0) as int) + "% armed)\nSupplies: " + (n[4] as int) + "\nBring weapons, ammo and aid to The Castle by convoy.")
        endif
    elseif aiItem == 4
        int stance = (DPLC:Plugin.FrontStanceNow() + 1) % 4
        DPLC:Plugin.SetFrontStance(stance)
        string[] names = new string[4]
        names[0] = "off: you give every order"
        names[1] = "ATTACK: armies go out on their own"
        names[2] = "HOLD: keep what we have"
        names[3] = "FALL BACK: save garrisons that cannot hold"
        Debug.MessageBox("Front commander: " + names[stance])
    elseif aiItem == 5
        DPLC:Plugin.SetAutoGarrison(!DPLC:Plugin.AutoGarrisonOn())
        if DPLC:Plugin.AutoGarrisonOn()
            Debug.MessageBox("Automatic garrisons: ON. The front gets men, the rear keeps few.")
        else
            Debug.MessageBox("Automatic garrisons: OFF. Use the Garrisons box.")
        endif
    elseif aiItem == 6
        ctl.PSpyMissionNow = (ctl.PSpyMissionNow + 1) % 6
        RefreshSpyTargets(ctl)
        ShowSpyOrder(ctl, "")
    elseif aiItem == 7
        RefreshSpyTargets(ctl)
        if ctl.PSpyTargets && ctl.PSpyTargets.Length > 0
            ctl.PSpyTargetIndex = (ctl.PSpyTargetIndex + 1) % ctl.PSpyTargets.Length
        endif
        ShowSpyOrder(ctl, "")
    elseif aiItem == 8
        string target = SpyTarget(ctl)
        if ctl.PSpyMissionNow != 5 && target == ""
            ShowSpyOrder(ctl, "No target for this mission.")
            return
        endif
        int agent = DPLC:Plugin.SendSpy(ctl.PSpyMissionNow, target)
        if agent > 0
            ShowSpyOrder(ctl, "The agent is on the way. Report in about a day.")
        else
            ShowSpyOrder(ctl, "Refused: no free agent, or not a valid target.")
        endif
    elseif aiItem == 9
        DPLC:Plugin.SetQuartermaster(!DPLC:Plugin.QuartermasterOn())
        string arsenal = DPLC:Plugin.NodeName(DPLC:Plugin.ArsenalNode())
        if DPLC:Plugin.QuartermasterOn()
            float[] info = DPLC:Plugin.SupplyRunInfo()
            string text = "QUARTERMASTER: ON\nSupply runs to " + arsenal + " by\nthemselves, from the settlements\nwith the safest roads.\n"
            text += "They take food, water and aid\nfrom the workbench, never weapons,\narmor or ammo.\n"
            if info.Length >= 4
                text += "Kept at home: " + ((info[1] * 100.0) as int) + "% of each item.\n"
                text += "Escort: " + (info[0] as int) + " soldiers per run.\n"
                text += "Arsenal supplies now: " + (info[3] as int)
            endif
            Debug.MessageBox(text)
        else
            Debug.MessageBox("QUARTERMASTER: OFF\nSend supplies to " + arsenal + "\nwith a convoy crate yourself.")
        endif
    endif
EndFunction

Function CheckSupplyRuns(DPLC:Controller ctl) global
    string[] origins = DPLC:Plugin.NextSupplyRuns()
    if origins.Length == 0
        return
    endif
    string arsenal = DPLC:Plugin.ArsenalNode()
    float[] info = DPLC:Plugin.SupplyRunInfo()
    if info.Length < 4 || arsenal == ""
        return
    endif
    int sent = 0
    int i = 0
    while i < origins.Length
        int id = SendSupplyRun(ctl, origins[i], arsenal, info[0], info[1])
        if id > 0
            sent += 1
            Debug.Notification("Quartermaster: convoy #" + id + " from " + DPLC:Plugin.NodeName(origins[i]) + " to " + DPLC:Plugin.NodeName(arsenal) + ".")
        endif
        i += 1
    endwhile
    if sent == 0
        DPLC:Plugin.NoteDiagnostic("Quartermaster: " + origins.Length + " runs due, nothing to send (empty workbenches or no escort)")
    endif
EndFunction

int Function SendSupplyRun(DPLC:Controller ctl, string asOrigin, string asArsenal, float afEscort, float afKeep) global
    ObjectReference bench = DPLC:WorldData.NodeRef(ctl, asOrigin)
    if !bench
        return 0
    endif
    Form[] stock = bench.GetInventoryItems()
    Form[] foods = DPLC:Plugin.FilterSupplyFoods(stock)
    Form[] items = new Form[0]
    int[] counts = new int[0]
    int i = 0
    while foods && i < foods.Length && i < ctl.SUPPLY_SCAN_MAX && items.Length < ctl.SUPPLY_KINDS_MAX
        Form food = foods[i]
        if food
            int have = bench.GetItemCount(food)
            int take = have - Math.Ceiling(have * afKeep)
            if take > 0
                bench.RemoveItem(food, take, true)
                items.Add(food)
                counts.Add(take)
            endif
        endif
        i += 1
    endwhile
    if items.Length == 0
        return 0
    endif
    float troops = afEscort
    if troops > DPLC:Plugin.Manpower()
        troops = Math.Floor(DPLC:Plugin.Manpower())
    endif
    float bonus = DPLC:Plugin.RecruitBonus()
    float power = DPLC:Plugin.EscortPower(troops, 0.0, 0.0, 0.0, DPLC:WorldData.Me(ctl).GetLevel(), bonus, 0.0)
    float morale = DPLC:Plugin.EscortMorale(troops, 0.0, 0.0, 0.0, bonus, 0.0)
    int brahmin = 1
    int id = DPLC:Plugin.Dispatch("Supply run", asOrigin, asArsenal, 0, brahmin, power, items, counts, troops, 0.0, morale)
    while id == -4 && brahmin < 4  ; over capacity: another pack animal
        brahmin += 1
        id = DPLC:Plugin.Dispatch("Supply run", asOrigin, asArsenal, 0, brahmin, power, items, counts, troops, 0.0, morale)
    endwhile
    if id <= 0
        DPLC:WorldData.GiveToNode(ctl, asOrigin, items, counts)
    endif
    return id
EndFunction

Function RefreshSpyTargets(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    if ctl.PSpyMissionNow == 2  ; agitation: occupied settlements
        ctl.PSpyTargets = DPLC:Plugin.OrderTargets(ctl.ORDER_LIBERATE, ctl.PTickX, ctl.PTickY)
    elseif ctl.PSpyMissionNow == 5
        ctl.PSpyTargets = new string[0]
    else
        ctl.PSpyTargets = DPLC:Plugin.SpyTargets()
    endif
    if !ctl.PSpyTargets || ctl.PSpyTargetIndex >= ctl.PSpyTargets.Length
        ctl.PSpyTargetIndex = 0
    endif
EndFunction

string Function SpyTarget(DPLC:Controller ctl) global
    if ctl.PSpyMissionNow == 5 || !ctl.PSpyTargets || ctl.PSpyTargetIndex >= ctl.PSpyTargets.Length
        return ""
    endif
    return ctl.PSpyTargets[ctl.PSpyTargetIndex]
EndFunction

Function ShowSpyOrder(DPLC:Controller ctl, string asNote) global
    string target = SpyTarget(ctl)
    string text = "SPY MISSION: " + DPLC:Plugin.SpyMissionName(ctl.PSpyMissionNow) + "\n"
    if ctl.PSpyMissionNow == 5
        text += "Target: their spies among our settlers\n"
    elseif target == ""
        text += "Target: none\n"
    elseif ctl.PSpyMissionNow == 2
        text += "Target: " + DPLC:Plugin.NodeName(target) + "\n"
    else
        text += "Target: " + DPLC:Plugin.ZoneName(DPLC:Plugin.FindZone(target)) + "\n"
    endif
    float chance = DPLC:Plugin.SpyChanceNow(ctl.PSpyMissionNow)
    if chance < 0.0
        text += "No agent free."
    else
        text += "Chance: about " + ((chance * 100.0) as int) + " percent. Caught if it fails: maybe."
    endif
    if asNote != ""
        text += "\n" + asNote
    endif
    Debug.MessageBox(text)
EndFunction

int Function BuildTier(DPLC:Controller ctl, string asSite) global
    if ctl.PChosenTier >= 0 && ctl.PChosenTier < DPLC:Plugin.TierCount()
        return ctl.PChosenTier
    endif
    return DPLC:Plugin.SiteTier(asSite)
EndFunction

Function HoloNextTier(DPLC:Controller ctl) global
    ctl.PChosenTier += 1
    if ctl.PChosenTier >= DPLC:Plugin.TierCount()
        ctl.PChosenTier = -1
    endif
    if CurrentSite(ctl) == ""
        HoloNextSite(ctl)
    else
        ShowSite(ctl)
    endif
EndFunction

Function HoloCheckpointHere(DPLC:Controller ctl) global
    if !ctl.PTickOutdoors
        Debug.MessageBox("Move outdoors onto a Commonwealth road to establish a checkpoint.")
        return
    endif
    string[] preview = DPLC:Plugin.PreviewRoadsideSite(ctl.PTickX, ctl.PTickY)
    if !preview || preview.Length < 4 || preview[0] != "1"
        string reason = "Move onto a Commonwealth road away from existing checkpoints to build here."
        if preview && preview.Length >= 4 && preview[3] != ""
            reason = preview[3]
        endif
        Debug.MessageBox(reason)
        return
    endif
    bool createdNew = preview[1] != "1"
    string node = DPLC:Plugin.RoadsideSite(ctl.PTickX, ctl.PTickY)
    if node == "" || DPLC:Plugin.SiteTier(node) < 0
        if createdNew && node != ""
            DPLC:Plugin.RollbackRoadside(node)
        endif
        Debug.MessageBox("Cannot place a roadside checkpoint at this position.")
        return
    endif
    ctl.PSiteIds = new string[1]
    ctl.PSiteIds[0] = node
    ctl.PSiteIndex = 0
    ctl.PChosenTier = -1
    if !ctl.DPLC_CheckpointMenu  ; CK part P not done yet: the Checkpoints menu builds it
        ShowSite(ctl)
        Debug.Notification("Site marked. Checkpoints menu: Size, then Build.")
        return
    endif
    ; Confirm and pick the size right here, no more menus.
    float[] at = DPLC:Plugin.NodePosition(node)
    Location loc = DPLC:WorldData.NodeLocation(ctl, node)
    if !loc && at.Length >= 2
        int id = DPLC:Plugin.SiteLocationNear(at[0], at[1], 8000.0)
        if id != 0
            loc = Game.GetFormFromFile(id, "Fallout4.esm") as Location
        endif
    endif
    ShowMarker(ctl, PlaceOrderMarker(ctl, at), loc)
    int count = DPLC:Plugin.TierCount()
    bool done = false
    while !done
        int tier = BuildTier(ctl, node)
        int advised = DPLC:Plugin.SiteTier(node)
        int pick = ctl.DPLC_CheckpointMenu.Show(tier + 1, count, advised + 1, DPLC:Plugin.TierTroops(tier), DPLC:Plugin.SiteDanger(node))
        if pick == 0
            ctl.PChosenTier = tier - 1
            if ctl.PChosenTier < 0
                ctl.PChosenTier = 0
            endif
        elseif pick == 1
            ctl.PChosenTier = tier + 1
            if ctl.PChosenTier >= count
                ctl.PChosenTier = count - 1
            endif
        elseif pick == 2
            done = true
            if tier < advised
                Debug.Notification("Smaller than advised: it may be overrun.")
            endif
            HoloBuildSite(ctl)  ; tells what was sent, or what is missing
        else
            done = true
            if createdNew
                DPLC:Plugin.RollbackRoadside(node)
            endif
            HoloClearMarker(ctl)
        endif
    endwhile
EndFunction

string Function CurrentSite(DPLC:Controller ctl) global
    if !ctl.PSiteIds || ctl.PSiteIndex >= ctl.PSiteIds.Length
        return ""
    endif
    return ctl.PSiteIds[ctl.PSiteIndex]
EndFunction

Function HoloNextSite(DPLC:Controller ctl) global
    string current = CurrentSite(ctl)
    ctl.PSiteIds = DPLC:Plugin.CheckpointSites()  ; the list changes as checkpoints go up
    ctl.PSiteIndex = 0
    if current != "" && ctl.PSiteIds.Length > 0
        ctl.PSiteIndex = (ctl.PSiteIds.Find(current) + 1) % ctl.PSiteIds.Length  ; gone (-1): the first
    endif
    ShowSite(ctl)
EndFunction

Function ShowSite(DPLC:Controller ctl) global
    string site = CurrentSite(ctl)
    string autoText = "OFF"
    if DPLC:Plugin.AutoCheckpoints()
        autoText = "ON"
    endif
    string text = "CHECKPOINT SITE\n"
    if site == ""
        HoloClearMarker(ctl)
        text += "None: every chokepoint is held.\n"
    else
        ShowMarker(ctl, PlaceOrderMarker(ctl, DPLC:Plugin.NodePosition(site)), DPLC:WorldData.NodeLocation(ctl, site))  ; roads.json "location" names it
        int advised = DPLC:Plugin.SiteTier(site)
        int tier = BuildTier(ctl, site)
        text += DPLC:Plugin.NodeName(site) + " (" + (ctl.PSiteIndex + 1) + " of " + ctl.PSiteIds.Length + ")\n"
        text += "Danger " + DPLC:Plugin.SiteDanger(site) + ". Advised: " + DPLC:Plugin.TierName(advised) + "\n"
        text += "Size: " + DPLC:Plugin.TierName(tier)
        if ctl.PChosenTier < 0
            text += " (advised)\n"
        else
            text += " (your choice)\n"
        endif
        if tier < advised
            text += "WARNING: too small for this danger. Likely overrun.\n"
        elseif tier > advised
            text += "Bigger than needed: costs more men and materials.\n"
        endif
        text += "Needs: " + DPLC:Checkpoints3D.MaterialsText(ctl, tier) + "\n"
        string payer = DPLC:Checkpoints3D.CheckpointPayer(ctl, site, tier)
        if payer == ""
            text += "The 5 nearest settlements lack some of it.\n"
        else
            text += "From: " + DPLC:Plugin.NodeName(payer) + " and nearby\n"
        endif
        text += "Soldiers: " + DPLC:Plugin.TierTroops(tier) + " (pool " + (DPLC:Plugin.Manpower() as int) + ")\n"
        text += "By convoy, then " + (DPLC:Plugin.CheckpointBuildHours() as int) + " h to build.\n"
    endif
    text += "Automatic checkpoints: " + autoText + " (" + DPLC:Plugin.AutoCheckpointCount() + " built)"
    Debug.MessageBox(text)
EndFunction

Function HoloBuildSite(DPLC:Controller ctl) global
    string site = CurrentSite(ctl)
    if site == ""
        HoloNextSite(ctl)
        return
    endif
    int tier = BuildTier(ctl, site)
    int troops = DPLC:Plugin.TierTroops(tier)
    if DPLC:Plugin.Manpower() < troops as float
        Debug.MessageBox("This checkpoint needs " + troops + " soldiers. Not enough to spare.")
        return
    endif
    string payer = DPLC:Checkpoints3D.CheckpointPayer(ctl, site, tier)
    if payer == ""
        Debug.MessageBox("The 5 settlements nearest to " + DPLC:Plugin.NodeName(site) + " lack some of the materials.")
        return
    endif
    int id = DPLC:Checkpoints3D.SendBuildConvoy(ctl, site, payer, false, tier)
    ctl.PChosenTier = -1  ; the next site starts from the advice again
    if id <= 0
        Debug.MessageBox("C.H.A.S.E.: cannot send the convoy (site taken, or no road).")
        return
    endif
    HoloClearMarker(ctl)
    ctl.PSiteIds = new string[0]  ; the next "Next site" starts from the most dangerous again
    Debug.MessageBox("Construction convoy #" + id + " left " + DPLC:Plugin.NodeName(payer) + " for " + DPLC:Plugin.NodeName(site) + ".\n" + troops + " soldiers. Then " + (DPLC:Plugin.CheckpointBuildHours() as int) + " h to build.")
EndFunction

Function HoloNextOwnPost(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    string current = ""
    if ctl.POwnPostIds && ctl.POwnPostIndex < ctl.POwnPostIds.Length
        current = ctl.POwnPostIds[ctl.POwnPostIndex]
    endif
    ctl.POwnPostIds = DPLC:Plugin.OwnCheckpoints(ctl.PTickX, ctl.PTickY)
    ctl.POwnPostIndex = 0
    if ctl.POwnPostIds.Length == 0
        HoloClearMarker(ctl)
        Debug.MessageBox("C.H.A.S.E.: we hold no checkpoint.")
        return
    endif
    if current != ""
        ctl.POwnPostIndex = (ctl.POwnPostIds.Find(current) + 1) % ctl.POwnPostIds.Length
    endif
    string post = ctl.POwnPostIds[ctl.POwnPostIndex]
    ShowMarker(ctl, PlaceOrderMarker(ctl, DPLC:Plugin.NodePosition(post)), DPLC:WorldData.NodeLocation(ctl, post))
    Debug.MessageBox("Our post at " + DPLC:Plugin.NodeName(post) + " (" + (ctl.POwnPostIndex + 1) + " of " + ctl.POwnPostIds.Length + "), " + DPLC:Plugin.CheckpointTroopsAt(post) + " men.\nBlow it up: nothing is left for the enemy; the men come home.")
EndFunction

Function HoloScuttle(DPLC:Controller ctl) global
    if !ctl.POwnPostIds || ctl.POwnPostIndex >= ctl.POwnPostIds.Length
        HoloNextOwnPost(ctl)
        return
    endif
    string post = ctl.POwnPostIds[ctl.POwnPostIndex]
    if DPLC:Plugin.ScuttleCheckpoint(post)
        HoloClearMarker(ctl)
        ctl.POwnPostIds = new string[0]
        if post == ctl.PSetNode
            DPLC:Checkpoints3D.ClearCheckpointSet(ctl)  ; it is gone in 3D too
        endif
    else
        Debug.MessageBox("C.H.A.S.E.: " + DPLC:Plugin.NodeName(post) + " is not ours any more.")
    endif
EndFunction

Function HoloToggleAutoCheckpoints(DPLC:Controller ctl) global
    bool on = !DPLC:Plugin.AutoCheckpoints()
    DPLC:Plugin.SetAutoCheckpoints(on)
    if on
        Debug.MessageBox("Automatic checkpoints: ON.\nAt most one a day, on the most dangerous chokepoint: a convoy brings materials from a nearby workbench.")
    else
        Debug.MessageBox("Automatic checkpoints: OFF.\nThe ones already built stay; quiet ones are left unmanned.")
    endif
EndFunction

Function GiveHolotape(DPLC:Controller ctl) global
    if ctl.DPLC_ChaseHolotape && !ctl.PHolotapeGiven
        ctl.PHolotapeGiven = true
        if DPLC:WorldData.Me(ctl).GetItemCount(ctl.DPLC_ChaseHolotape) == 0
            DPLC:WorldData.Me(ctl).AddItem(ctl.DPLC_ChaseHolotape)
        endif
    endif
EndFunction

Function HoloSetKind(DPLC:Controller ctl, int aiKind) global
    ctl.POrderKind = aiKind
    Actor player = DPLC:WorldData.Me(ctl)
    ctl.POrderTargetIds = DPLC:Plugin.OrderTargets(aiKind, ctl.PTickX, ctl.PTickY)
    ctl.POrderIndex = 0
    int[] plans = DPLC:Plugin.OrderPlans(aiKind)
    if plans.Length > 0 && plans.Find(ctl.POrderPlan) < 0
        ctl.POrderPlan = plans[0]  ; the old plan does not suit this kind of order
    endif
    MarkOrderTarget(ctl)
    ShowOrder(ctl)
EndFunction

Function HoloNextTarget(DPLC:Controller ctl) global
    if !ctl.POrderTargetIds || ctl.POrderTargetIds.Length == 0
        HoloSetKind(ctl, ctl.POrderKind)
        return
    endif
    ctl.POrderIndex = (ctl.POrderIndex + 1) % ctl.POrderTargetIds.Length
    MarkOrderTarget(ctl)
    ShowOrder(ctl)
EndFunction

Function HoloNextPlan(DPLC:Controller ctl) global
    int[] plans = DPLC:Plugin.OrderPlans(ctl.POrderKind)
    if plans.Length == 0
        ctl.POrderPlan = (ctl.POrderPlan + 1) % ctl.PLAN_COUNT
    else
        ctl.POrderPlan = plans[(plans.Find(ctl.POrderPlan) + 1) % plans.Length]  ; Find -1 -> the first
    endif
    ShowOrder(ctl)
EndFunction

Function HoloSetTroops(DPLC:Controller ctl, int aiPreset) global
    ctl.POrderTroops = aiPreset
    ShowOrder(ctl)
EndFunction

string Function OrderTarget(DPLC:Controller ctl) global
    if !ctl.POrderTargetIds || ctl.POrderIndex >= ctl.POrderTargetIds.Length
        return ""
    endif
    return ctl.POrderTargetIds[ctl.POrderIndex]
EndFunction

string Function OrderKindName(DPLC:Controller ctl, int aiKind) global
    if aiKind == ctl.ORDER_RAID
        return "Raid"
    elseif aiKind == ctl.ORDER_LIBERATE
        return "Liberate"
    elseif aiKind == ctl.ORDER_POST
        return "Take enemy post"
    elseif aiKind == ctl.ORDER_DIVERSION
        return "Feint"
    endif
    return "Assault"
EndFunction

bool Function OrderOnNode(DPLC:Controller ctl) global
    return ctl.POrderKind == ctl.ORDER_LIBERATE || ctl.POrderKind == ctl.ORDER_POST
EndFunction

string Function OrderTargetName(DPLC:Controller ctl, string asTarget) global
    if ctl.POrderKind == ctl.ORDER_POST
        return DPLC:Plugin.NodeName(asTarget) + " (" + DPLC:Plugin.CheckpointFaction(asTarget) + ")"
    elseif OrderOnNode(ctl)
        return DPLC:Plugin.NodeName(asTarget)
    endif
    return DPLC:Plugin.ZoneName(DPLC:Plugin.FindZone(asTarget))
EndFunction

Location Function OrderTargetLocation(DPLC:Controller ctl, string asTarget) global
    if OrderOnNode(ctl)
        Location own = DPLC:WorldData.NodeLocation(ctl, asTarget)
        if own
            return own
        endif
        ; Seen 2026-11-15: a post on a road ("Road near Quincy") has no Location, so the
        ; objective read "C.H.A.S.E. target: [...]": the nearest place names it.
        float[] at = DPLC:Plugin.NodePosition(asTarget)
        if at.Length >= 2
            int id = DPLC:Plugin.SiteLocationNear(at[0], at[1], 12000.0)
            if id != 0
                return Game.GetFormFromFile(id, "Fallout4.esm") as Location
            endif
        endif
        return None
    endif
    return ZoneNameLocation(ctl, DPLC:Plugin.FindZone(asTarget))
EndFunction

Location Function ZoneLocation(DPLC:Controller ctl, int aiZone) global
    Location loc = DPLC:WorldData.NodeLocation(ctl, DPLC:Plugin.ZoneLair(aiZone))
    if !loc && DPLC:Plugin.ZoneLocationID(aiZone) != 0
        loc = Game.GetFormFromFile(DPLC:Plugin.ZoneLocationID(aiZone), DPLC:Plugin.ZoneLocationFile(aiZone)) as Location
    endif
    return loc
EndFunction

Location Function ZoneNameLocation(DPLC:Controller ctl, int aiZone) global
    Location loc = ZoneLocation(ctl, aiZone)
    float[] at = DPLC:Plugin.ZonePosition(aiZone)
    if !loc && at.Length >= 2
        ; Seen 2026-11-12: the Riptide and Kendall showed "Hangman's Alley" (the nearest
        ; node with a Location was a settlement). A place in the sector names it first.
        int id = DPLC:Plugin.SiteLocationNear(at[0], at[1], 12000.0)
        if id != 0
            loc = Game.GetFormFromFile(id, "Fallout4.esm") as Location
        endif
    endif
    if !loc && at.Length >= 2
        loc = DPLC:WorldData.NodeLocation(ctl, DPLC:Plugin.NearestNodeId(at[0], at[1], 40000.0))
    endif
    return loc
EndFunction

float Function OrderTroopCount(DPLC:Controller ctl) global
    float pool = DPLC:Plugin.Manpower()
    float n = ctl.POrderTroops as float
    if ctl.POrderTroops == -1
        n = Math.Floor(pool / 2.0) as float
    elseif ctl.POrderTroops == -2 || n > pool
        n = Math.Floor(pool) as float
    endif
    return n
EndFunction

Function ShowOrder(DPLC:Controller ctl) global
    RefreshOrderTargets(ctl)  ; a sector may have changed hands since the list was made
    string target = OrderTarget(ctl)
    string text = "ORDER: " + OrderKindName(ctl, ctl.POrderKind) + "\n"
    if target == ""
        if ctl.POrderKind == ctl.ORDER_LIBERATE
            text += "Target: none (no settlement is occupied)\n"
        elseif ctl.POrderKind == ctl.ORDER_POST
            text += "Target: none (no enemy post)\n"
        else
            text += "Target: none (no enemy sector)\n"
        endif
    else
        text += "Target: " + OrderTargetName(ctl, target) + " (" + (ctl.POrderIndex + 1) + " of " + ctl.POrderTargetIds.Length + ")\n"
    endif
    text += "Plan: " + DPLC:Plugin.PlanName(ctl.POrderPlan) + "\n"
    text += DPLC:Plugin.PlanBlurb(ctl.POrderPlan) + "\n"
    if ctl.POrderPlan == ctl.PLAN_BARRAGE
        string guns = DPLC:Plugin.GunsLine(ctl.POrderKind, target)
        if guns == ""
            guns = "Guns: none until the Castle's guns are restored."
        endif
        text += guns + "\n"
        if target != "" && DPLC:Plugin.EffectiveOrderPlan(ctl.POrderKind, target, ctl.POrderPlan) != ctl.POrderPlan
            text += "(So it is fought as " + DPLC:Plugin.PlanName(DPLC:Plugin.EffectiveOrderPlan(ctl.POrderKind, target, ctl.POrderPlan)) + ")\n"
        endif
    endif
    text += "Commander: " + CommanderName(ctl) + "\n"
    text += "Troops: " + (OrderTroopCount(ctl) as int) + " Minutemen (reserve " + (DPLC:Plugin.Manpower() as int) + ")\n"
    if target != ""
        string problem = DPLC:Plugin.OrderProblem(ctl.POrderKind, target, OrderTroopCount(ctl), 0.0, ctl.POrderPlan)
        float chance = DPLC:Plugin.ForecastOrder(ctl.POrderKind, target, OrderTroopCount(ctl), 0.0, ctl.POrderPlan)
        if problem != ""
            text += "CANNOT SEND: " + problem
        elseif chance < 0.0
            text += "Win chance: refused (no troops, or already under way)"
        else
            text += "Win chance: about " + ((chance * 100.0) as int) + " percent"
            if chance < ctl.LOW_CHANCE
                text += "\nWARNING: likely to fail."
            endif
            text += RaidHint(ctl, target)
        endif
    endif
    Debug.MessageBox(text)
EndFunction

string Function RaidHint(DPLC:Controller ctl, string asTarget) global
    if ctl.POrderKind != ctl.ORDER_RAID
        return ""
    endif
    string hint = "\nRaid: loot home, them weak a few days. No ground taken."
    float take = DPLC:Plugin.ForecastOrder(ctl.ORDER_ASSAULT, asTarget, OrderTroopCount(ctl), 0.0, ctl.PLAN_FRONTAL)
    if take >= 0.7
        hint += "\nAn assault would likely take it (about " + ((take * 100.0) as int) + " percent)."
    endif
    return hint
EndFunction

Function HoloSend(DPLC:Controller ctl) global
    string target = OrderTarget(ctl)
    if target == ""
        ShowOrder(ctl)
        return
    endif
    float troops = OrderTroopCount(ctl)
    string problem = DPLC:Plugin.OrderProblem(ctl.POrderKind, target, troops, 0.0, ctl.POrderPlan)
    if problem != ""
        Debug.MessageBox("C.H.A.S.E.: cannot send. " + problem)
        return
    endif
    float chance = DPLC:Plugin.ForecastOrder(ctl.POrderKind, target, troops, 0.0, ctl.POrderPlan)
    if chance < 0.0
        Debug.MessageBox("C.H.A.S.E.: order refused. No troops to send, or it is already under way.")
        return
    endif
    if chance < ctl.LOW_CHANCE
        Debug.MessageBox("WARNING: about " + ((chance * 100.0) as int) + " percent. This order is likely to fail.")
    endif
    if ctl.DPLC_OrderConfirmMenu
        Location loc = OrderTargetLocation(ctl, target)
        LocationAlias where = ctl.GetAlias(ctl.ORDER_LOCATION_ALIAS) as LocationAlias
        if where && loc
            where.ForceLocationTo(loc)
            DPLC:Plugin.SetAliasText(ctl, ctl.ORDER_LOCATION_ALIAS, loc)
        endif
        if ctl.DPLC_OrderConfirmMenu.Show(troops, chance * 100.0) != 0
            return  ; Cancel
        endif
    endif
    ; The army marches from the nearest settlement and fights on arrival;
    ; the target marker stays so the player can meet it there.
    int id = DPLC:Plugin.StartMarch(ctl.POrderKind, target, troops, 0.0, ctl.POrderPlan)
    if id == -999999  ; no man's land and nowhere to march from: held at once
        Debug.MessageBox(OrderTargetName(ctl, target) + ": nobody holds it. " + (troops as int) + " Minutemen take it without a fight.")
        return
    endif
    if id == 0
        Debug.MessageBox("C.H.A.S.E.: order refused.")
        return
    endif
    MarkOrderTarget(ctl)
    RefreshOrderObjective(ctl)
    if id > 0
        float hours = DPLC:Plugin.MarchHoursLeft(id)
        string dark = ""
        if ctl.POrderPlan == ctl.PLAN_NIGHT && !DPLC:Battle3D.IsNight(ctl, hours)
            dark = "\nThey lie low there until dark (20:00)."
        endif
        Debug.MessageBox(OrderKindName(ctl, ctl.POrderKind) + " on " + OrderTargetName(ctl, target) + ": army #" + id + " (" + (troops as int) + " Minutemen) is marching.\nArrives in about " + (Math.Ceiling(hours) as int) + " h." + dark + " Be there to lead it.")
        return
    endif
    id = -id  ; no settlement to march from: the battle started at once
    Debug.MessageBox(OrderKindName(ctl, ctl.POrderKind) + " on " + OrderTargetName(ctl, target) + " under way (#" + id + ", " + DPLC:Plugin.PlanName(DPLC:Plugin.EffectiveOrderPlan(ctl.POrderKind, target, ctl.POrderPlan)) + ", " + (troops as int) + " Minutemen).")
EndFunction

Function MarkOrderTarget(DPLC:Controller ctl) global
    if ctl.PWindowReady && UI.IsMenuOpen(ctl.WINDOW_MENU)
        ctl.PMarkerPending = true
        return
    endif
    ctl.PMarkerPending = false
    string target = OrderTarget(ctl)
    if target == ""
        HoloClearMarker(ctl)
        return
    endif
    Location loc = OrderTargetLocation(ctl, target)  ; may be borrowed, for the name only
    ObjectReference ref = None
    if ctl.POrderKind == ctl.ORDER_LIBERATE
        ref = DPLC:WorldData.NodeRef(ctl, target)
    elseif ctl.POrderKind == ctl.ORDER_POST  ; the crossroads itself
        ref = PlaceOrderMarker(ctl, DPLC:Plugin.NodePosition(target))
    endif
    if !ref && !OrderOnNode(ctl)
        ; Seen in game 2026-11-08: the game's own Location map marker (native
        ; LocationMarker) crashed the game or pointed elsewhere on 1.11.240. Our own
        ; marker goes on the sector's lair, else its centre (still dynamic).
        ref = PlaceOrderMarker(ctl, ZoneTargetPoint(ctl, DPLC:Plugin.FindZone(target)))
    endif
    ShowMarker(ctl, ref, loc)
EndFunction

float[] Function ZoneTargetPoint(DPLC:Controller ctl, int aiZone) global
    string lair = DPLC:Plugin.ZoneLair(aiZone)
    if lair != ""
        float[] at = DPLC:Plugin.NodePosition(lair)
        if at.Length >= 3
            return at
        endif
    endif
    float[] centre = DPLC:Plugin.ZonePosition(aiZone)
    if centre.Length >= 3
        centre[2] = DPLC:WorldData.Me(ctl).GetPositionZ()  ; no height known: keep the compass sane
    endif
    return centre
EndFunction

ObjectReference Function PlaceOrderMarker(DPLC:Controller ctl, float[] afPos) global
    if !afPos || afPos.Length < 3
        return None
    endif
    ObjectReference anchor = Game.GetFormFromFile(ctl.WorldAnchorID, "Fallout4.esm") as ObjectReference
    if !anchor
        return None
    endif
    if ctl.POrderMarker
        ctl.POrderMarker.MoveTo(anchor)
    else
        ctl.POrderMarker = anchor.PlaceAtMe(ctl.XMarkerHeading, 1, true)
    endif
    ctl.POrderMarker.SetPosition(afPos[0], afPos[1], afPos[2])
    return ctl.POrderMarker
EndFunction

Function UpdateArmyMarkers(DPLC:Controller ctl) global
    if !ctl.PArmySlotOn || ctl.PArmySlotOn.Length != ctl.ARMY_MARKER_COUNT
        ; First run (or a save from before): treat every slot as filled once, so what
        ; an older version left on the map is cleared.
        ctl.PArmySlotOn = new bool[3]
        ctl.PArmyMarkerX = new float[3]
        ctl.PArmyMarkerY = new float[3]
        ctl.PArmySlotOn[0] = true
        ctl.PArmySlotOn[1] = true
        ctl.PArmySlotOn[2] = true
        ctl.PArmyShownLast = 3
    endif
    int[] marches = DPLC:Plugin.MarchIds()
    if marches.Length == 0 && ctl.PArmyShownLast == 0
        return
    endif
    if !ctl.PTickOutdoors
        return  ; inside, or elsewhere: leave the markers as they are
    endif
    ReferenceAlias first = ctl.GetAlias(ctl.ARMY_MARKER_FIRST_ALIAS) as ReferenceAlias
    if !first
        return  ; CK part L not done yet
    endif
    if !ctl.PArmyMarkers || ctl.PArmyMarkers.Length != ctl.ARMY_MARKER_COUNT
        ctl.PArmyMarkers = new ObjectReference[3]
    endif
    ObjectReference anchor = None
    ; read once: each ctl.X is a call into the Controller (the arrays are the same ones,
    ; written below)
    ObjectReference[] markers = ctl.PArmyMarkers
    float[] markerX = ctl.PArmyMarkerX
    float[] markerY = ctl.PArmyMarkerY
    bool[] slotOn = ctl.PArmySlotOn
    int markerCount = ctl.ARMY_MARKER_COUNT
    int firstAlias = ctl.ARMY_MARKER_FIRST_ALIAS
    float near = ctl.ARMY_MARKER_NEAR
    int shown = 0
    int k = 0
    while k < markerCount
        float[] at = new float[0]
        if k < marches.Length
            at = DPLC:Plugin.ConvoyPosition(marches[k])
        endif
        ; Seen in game 2026-11-11: fast travel to the settlement an army had just left
        ; crashed on arrival. Near the player (the loaded area) there is no marker: the
        ; column itself is seen on the road (CheckMarchers); markers only far away.
        if at.Length >= 3 && DPLC:WorldData.PlayerDist(ctl, at[0], at[1]) <= near
            at = new float[0]
        endif
        if at.Length >= 3
            ; Seen in game 2026-11-11: a crash as an army arrived, the marker having been
            ; moved every tick. It now moves only when the column has gone 2000 units,
            ; and never in the tick the army arrives (the slot is cleared first).
            bool place = !markers[k]
            float dx = markerX[k] - at[0]
            float dy = markerY[k] - at[1]
            if place || dx * dx + dy * dy > 4000000.0 || !slotOn[k]
                if !anchor
                    anchor = Game.GetFormFromFile(ctl.WorldAnchorID, "Fallout4.esm") as ObjectReference
                endif
                ReferenceAlias slot = ctl.GetAlias(firstAlias + k) as ReferenceAlias
                if anchor && slot
                    if place
                        markers[k] = anchor.PlaceAtMe(ctl.XMarkerHeading, 1, true)
                    endif
                    markers[k].MoveTo(anchor)  ; SetPosition alone never changes cells
                    markers[k].SetPosition(at[0], at[1], at[2])
                    markerX[k] = at[0]
                    markerY[k] = at[1]
                    if !slotOn[k]
                        slot.ForceRefTo(markers[k])
                        slotOn[k] = true
                    endif
                endif
            endif
            if slotOn[k]
                shown += 1
            endif
        elseif slotOn[k]
            ReferenceAlias slot = ctl.GetAlias(firstAlias + k) as ReferenceAlias
            if slot
                slot.Clear()
            endif
            slotOn[k] = false
        endif
        k += 1
    endwhile
    if shown > 0 && ctl.PArmyShownLast == 0
        ctl.SetObjectiveCompleted(ctl.ARMY_OBJECTIVE, false)
        ctl.SetObjectiveDisplayed(ctl.ARMY_OBJECTIVE, true, true)
    elseif shown == 0 && ctl.PArmyShownLast > 0
        ctl.SetObjectiveDisplayed(ctl.ARMY_OBJECTIVE, false)
    endif
    ctl.PArmyShownLast = shown
EndFunction

Function ShowMarker(DPLC:Controller ctl, ObjectReference akRef, Location akLoc) global
    ReferenceAlias target = ctl.GetAlias(ctl.ORDER_TARGET_ALIAS) as ReferenceAlias
    LocationAlias where = ctl.GetAlias(ctl.ORDER_LOCATION_ALIAS) as LocationAlias
    if !target || !where
        return  ; CK part C not done yet
    endif
    if akLoc
        where.ForceLocationTo(akLoc)
    else
        where.Clear()  ; no stale name from the previous target
    endif
    DPLC:Plugin.SetAliasText(ctl, ctl.ORDER_LOCATION_ALIAS, akLoc)
    if !akRef
        target.Clear()
        ctl.SetObjectiveDisplayed(ctl.ORDER_OBJECTIVE, false)
        return
    endif
    target.ForceRefTo(akRef)
    ; Shown once per place: the marker waits for the window to close (MarkOrderTarget),
    ; so this pops up once. Seen 2026-11-15: picking another post moved the marker while
    ; the quest list kept the old name (it keeps the text from when it was shown), so a
    ; new place shows the objective again.
    if !ctl.IsObjectiveDisplayed(ctl.ORDER_OBJECTIVE)
        ctl.SetObjectiveCompleted(ctl.ORDER_OBJECTIVE, false)
        ctl.SetObjectiveDisplayed(ctl.ORDER_OBJECTIVE, true, true)
    elseif akLoc != ctl.PShownTargetLocation
        ctl.SetObjectiveDisplayed(ctl.ORDER_OBJECTIVE, false)
        ctl.SetObjectiveDisplayed(ctl.ORDER_OBJECTIVE, true, true)
    endif
    ctl.PShownTargetLocation = akLoc
EndFunction

Function RefreshOrderObjective(DPLC:Controller ctl) global
    if ctl.IsObjectiveDisplayed(ctl.ORDER_OBJECTIVE)
        ctl.SetObjectiveDisplayed(ctl.ORDER_OBJECTIVE, false)
        ctl.SetObjectiveDisplayed(ctl.ORDER_OBJECTIVE, true, true)
    endif
EndFunction

Function HoloClearMarker(DPLC:Controller ctl) global
    ReferenceAlias target = ctl.GetAlias(ctl.ORDER_TARGET_ALIAS) as ReferenceAlias
    if target
        target.Clear()
    endif
    ctl.SetObjectiveDisplayed(ctl.ORDER_OBJECTIVE, false)
EndFunction

int Function OrderBattle(DPLC:Controller ctl) global
    int[] ids = DPLC:Plugin.BattleIds()
    if ids.Length == 0
        ctl.POrderBattleIndex = -1
        return 0
    endif
    if ctl.POrderBattleIndex < 0 || ctl.POrderBattleIndex >= ids.Length
        ctl.POrderBattleIndex = ids.Length - 1  ; the newest
    endif
    return ids[ctl.POrderBattleIndex]
EndFunction

Function HoloNextBattle(DPLC:Controller ctl) global
    int[] ids = DPLC:Plugin.BattleIds()
    if ids.Length == 0
        ctl.POrderBattleIndex = -1
        ShowMarches(ctl)
        return
    endif
    ctl.POrderBattleIndex = (ctl.POrderBattleIndex + 1) % ids.Length
    int battle = ids[ctl.POrderBattleIndex]
    string place = DPLC:Plugin.BattlePlace(battle)
    Location loc = DPLC:WorldData.NodeLocation(ctl, place)
    if !loc
        loc = ZoneLocation(ctl, DPLC:Plugin.BattleZone(battle))  ; a sector with no lair node
    endif
    ObjectReference ref = DPLC:WorldData.NodeRef(ctl, place)
    if !ref
        ref = PlaceOrderMarker(ctl, DPLC:Plugin.BattlePosition(battle))  ; never the game's Location marker
    endif
    ShowMarker(ctl, ref, loc)
    RefreshOrderObjective(ctl)
    ShowBattle(ctl, battle, "")
EndFunction

Function ShowMarches(DPLC:Controller ctl) global
    int[] marches = DPLC:Plugin.MarchIds()
    if marches.Length == 0
        Debug.MessageBox("C.H.A.S.E.: no battle under way.")
        return
    endif
    string text = "No battle yet. ARMIES ON THE MARCH:\n"
    int i = 0
    while i < marches.Length && i < 5
        text += DPLC:Plugin.MarchLine(marches[i]) + "\n"
        i += 1
    endwhile
    ; Seen in game 2026-11-08: a marker on the army, named after the target, read as
    ; "the target is here". The marker now goes on the target; the text says where the
    ; army is.
    float[] at = DPLC:Plugin.ConvoyPosition(marches[0])
    if at.Length >= 3
        string near = DPLC:Plugin.NearestNodeId(at[0], at[1], 40000.0)
        if near != ""
            text += "Army #" + marches[0] + " is near " + DPLC:Plugin.NodeName(near) + ".\n"
        endif
    endif
    string goal = DPLC:Plugin.MarchTarget(marches[0])
    int kind = DPLC:Plugin.MarchKind(marches[0])
    if kind == ctl.ORDER_LIBERATE
        ShowMarker(ctl, DPLC:WorldData.NodeRef(ctl, goal), DPLC:WorldData.NodeLocation(ctl, goal))
    elseif kind == ctl.ORDER_POST
        ShowMarker(ctl, PlaceOrderMarker(ctl, DPLC:Plugin.NodePosition(goal)), DPLC:WorldData.NodeLocation(ctl, goal))
    elseif goal != ""
        int zone = DPLC:Plugin.FindZone(goal)
        ShowMarker(ctl, PlaceOrderMarker(ctl, ZoneTargetPoint(ctl, zone)), ZoneNameLocation(ctl, zone))
    endif
    Debug.MessageBox(text)
EndFunction

Function ShowBattle(DPLC:Controller ctl, int aiBattle, string asNote) global
    string text = "BATTLE " + (ctl.POrderBattleIndex + 1) + " of " + DPLC:Plugin.BattleIds().Length + "\n"
    string place = DPLC:Plugin.BattlePlace(aiBattle)
    if place != ""
        text += DPLC:Plugin.NodeName(place) + "\n"
    else
        text += DPLC:Plugin.ZoneName(DPLC:Plugin.BattleZone(aiBattle)) + "\n"
    endif
    text += DPLC:Plugin.BattleLine(aiBattle) + "\n"
    string last = DPLC:Plugin.BattleNote(aiBattle)
    if last != ""
        text += "Last hour: " + last + "\n"
    endif
    float relief = DPLC:Plugin.ReliefOnWay(aiBattle)
    if relief >= 1.0
        text += "Enemy help on its way: " + (relief as int) + " men\n"
    endif
    text += "New plan: " + DPLC:Plugin.PlanName(ctl.POrderBattlePlan) + "\n"
    text += DPLC:Plugin.PlanBlurb(ctl.POrderBattlePlan) + "\n"
    text += "Commander: " + CommanderName(ctl) + "\n"
    text += "Reserve: " + (DPLC:Plugin.Manpower() as int) + " Minutemen"
    if asNote != ""
        text += "\n" + asNote
    endif
    Debug.MessageBox(text)
EndFunction

Function HoloNextBattlePlan(DPLC:Controller ctl) global
    ctl.POrderBattlePlan = (ctl.POrderBattlePlan + 1) % ctl.PLAN_COUNT
    int battle = OrderBattle(ctl)
    if battle <= 0
        Debug.MessageBox("C.H.A.S.E.: no battle under way.")
        return
    endif
    ShowBattle(ctl, battle, "")
EndFunction

Function HoloSendBattlePlan(DPLC:Controller ctl) global
    int battle = OrderBattle(ctl)
    string note = DPLC:Battle3D.SendBattlePlan(ctl, battle, ctl.POrderBattlePlan)
    if note == ""
        Debug.MessageBox("C.H.A.S.E.: no battle under way.")
        return
    endif
    ShowBattle(ctl, battle, note)
EndFunction

Function HoloRetreat(DPLC:Controller ctl) global
    int battle = OrderBattle(ctl)
    string note = DPLC:Battle3D.SendRetreat(ctl, battle)
    if note == ""
        Debug.MessageBox("C.H.A.S.E.: no battle under way.")
        return
    endif
    ShowBattle(ctl, battle, note)
EndFunction

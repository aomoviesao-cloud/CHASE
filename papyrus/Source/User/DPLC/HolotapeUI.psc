Scriptname DPLC:HolotapeUI Hidden
{Modular helper extracted from DPLC:Controller.}

; The holotape is a launcher (CK part R): Command window (the tab used last), War map,
; Post where I stand. Every menu it had is a tab of the command window.
Function HoloRun(DPLC:Controller ctl, int aiPage, int aiItem) global
    DPLC:WorldData.ReadPlayerSpot(ctl)  ; the window uses the player's position too
    ctl.PHoloPageNow = aiPage
    ctl.PHoloItemNow = aiItem
    if aiPage == 0 && aiItem == 2
        DPLC:CommandWindow.OpenWindow(ctl, ctl.WINDOW_MAP)
    elseif aiPage == 0 && aiItem == 4
        ctl.PPostsPick = 2  ; a post where I stand
        DPLC:CommandWindow.OpenWindow(ctl, ctl.WINDOW_POSTS)
    else
        DPLC:CommandWindow.OpenWindow(ctl, ctl.PWindowScreen)
    endif
EndFunction

; When the window does not load: the message boxes it replaced.
Function HoloRunBoxes(DPLC:Controller ctl, int aiPage, int aiItem) global
    if aiPage == 0 && aiItem == 4
        HoloCheckpointHere(ctl)
    endif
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

int Function BuildTier(DPLC:Controller ctl, string asSite) global
    if ctl.PChosenTier >= 0 && ctl.PChosenTier < DPLC:Plugin.TierCount()
        return ctl.PChosenTier
    endif
    return DPLC:Plugin.SiteTier(asSite)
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

Function GiveHolotape(DPLC:Controller ctl) global
    if ctl.DPLC_ChaseHolotape && !ctl.PHolotapeGiven
        ctl.PHolotapeGiven = true
        if DPLC:WorldData.Me(ctl).GetItemCount(ctl.DPLC_ChaseHolotape) == 0
            DPLC:WorldData.Me(ctl).AddItem(ctl.DPLC_ChaseHolotape)
        endif
    endif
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
        ; The pick becomes the one Liberate marker (it stays when other targets are
        ; looked at); no second "target" marker on the same workbench.
        ctl.PLiberateNode = target
        DPLC:SettlementWar.RefreshOccupied(ctl)
        ShowMarker(ctl, None, loc)
        return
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


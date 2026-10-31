Scriptname DPLC:Terminal extends ObjectReference
{Functions for the C.H.A.S.E. holotape's menu fragments (holotape only, no terminal
 furniture: owner's decision 2026-10-31). The page texts (Gen. Chase's manual) are
 authored in the Creation Kit; live data is shown with message boxes because holotape
 text cannot hold dynamic strings. See docs/CHASE_TERMINAL.md.}

Function ShowThreat() global
    Debug.MessageBox(DPLC:Plugin.ThreatReport())
EndFunction

Function ShowConvoys() global
    Debug.MessageBox(DPLC:Plugin.ConvoyReport())
EndFunction

Function ShowStats() global
    Debug.MessageBox(DPLC:Plugin.StatsReport())
EndFunction

Function ShowChokepoints() global
    Debug.MessageBox(DPLC:Plugin.ChokepointReport())
EndFunction

Function ShowSectors() global
    Debug.MessageBox(DPLC:Plugin.WarReport())
EndFunction

Function ShowBattles() global
    Debug.MessageBox(DPLC:Plugin.BattleReport())
EndFunction

; ---------------------------------------------------------------- checkpoints

; "Establish checkpoint here": the road node nearest to the player. Costs wood, steel
; and concrete from the player's inventory and two soldiers from the pool.
Function EstablishCheckpointHere(float afRadius = 3000.0) global
    int CHECKPOINT_MATERIAL = 10
    int CHECKPOINT_TROOPS = 2
    Actor player = Game.GetPlayer()
    string node = DPLC:Plugin.NearestNodeId(player.GetPositionX(), player.GetPositionY(), afRadius)
    if node == ""
        Debug.MessageBox("C.H.A.S.E.: No bridge or crossroads within reach. A checkpoint in a field guards the grass.")
        return
    endif
    Form wood = Game.GetFormFromFile(0x000731A3, "Fallout4.esm")
    Form steel = Game.GetFormFromFile(0x000731A4, "Fallout4.esm")
    Form concrete = Game.GetFormFromFile(0x00106D99, "Fallout4.esm")
    if player.GetItemCount(wood) < CHECKPOINT_MATERIAL || player.GetItemCount(steel) < CHECKPOINT_MATERIAL || player.GetItemCount(concrete) < CHECKPOINT_MATERIAL
        Debug.MessageBox("A checkpoint needs " + CHECKPOINT_MATERIAL + " wood, " + CHECKPOINT_MATERIAL + " steel and " + CHECKPOINT_MATERIAL + " concrete.")
        return
    endif
    if DPLC:Plugin.Manpower() < CHECKPOINT_TROOPS as float
        Debug.MessageBox("A checkpoint needs " + CHECKPOINT_TROOPS + " soldiers. None to spare.")
        return
    endif
    int id = DPLC:Plugin.AddCheckpoint(node, 1.0, CHECKPOINT_TROOPS as float)
    if id > 0
        player.RemoveItem(wood, CHECKPOINT_MATERIAL, true)
        player.RemoveItem(steel, CHECKPOINT_MATERIAL, true)
        player.RemoveItem(concrete, CHECKPOINT_MATERIAL, true)
        string verdict = "Chokepoint secured. We own this mile."
        if Utility.RandomInt(0, 1) == 1
            verdict = "A proper post. Watch the Threat Index drop."
        endif
        Debug.MessageBox("Checkpoint established at " + DPLC:Plugin.NodeName(node) + ".\n\n" + verdict)
    else
        Debug.MessageBox("C.H.A.S.E.: " + DPLC:Plugin.NodeName(node) + " is already held.")
    endif
EndFunction

; ---------------------------------------------------------------- operations
; Plans: 0 Frontal, 1 Flank, 2 Encircle, 3 Ambush, 4 Hit and run, 5 Feigned retreat,
; 6 Night raid, 7 Barrage, 8 Siege.

; Assault / raid the enemy sector nearest to the player with soldiers from the pools.
Function AssaultNearest(float afMinutemen = 10.0, float afSynths = 0.0, int aiPlan = 1) global
    int zone = NearestEnemyZone()
    if zone < 0
        Debug.MessageBox("C.H.A.S.E.: No enemy sector in reach.")
        return
    endif
    int id = DPLC:Plugin.OrderAssault(zone, afMinutemen, afSynths, aiPlan)
    Debug.MessageBox(OperationText(id, "Assault", zone, aiPlan))
EndFunction

Function RaidNearest(float afMinutemen = 6.0, float afSynths = 0.0, int aiPlan = 4) global
    int zone = NearestEnemyZone()
    if zone < 0
        Debug.MessageBox("C.H.A.S.E.: No enemy sector in reach.")
        return
    endif
    int id = DPLC:Plugin.OrderRaid(zone, afMinutemen, afSynths, aiPlan)
    Debug.MessageBox(OperationText(id, "Raid", zone, aiPlan))
EndFunction

; Free the occupied settlement nearest to the player (placeholder texts until the writer's).
Function LiberateNearest(float afMinutemen = 10.0, float afSynths = 0.0, int aiPlan = 1) global
    Actor player = Game.GetPlayer()
    string node = ""
    float best = 0.0
    int count = DPLC:Plugin.DestinationCount("")
    int i = 0
    while i < count
        string candidate = DPLC:Plugin.DestinationAt("", i)
        ObjectReference ref = Game.GetFormFromFile(DPLC:Plugin.NodeFormID(candidate), DPLC:Plugin.NodeFormFile(candidate)) as ObjectReference
        if DPLC:Plugin.SettlementOccupied(candidate) && ref
            float d = player.GetDistance(ref)
            if node == "" || d < best
                node = candidate
                best = d
            endif
        endif
        i += 1
    endwhile
    if node == ""
        Debug.MessageBox("(No settlement is occupied.)")
        return
    endif
    int id = DPLC:Plugin.OrderLiberation(node, afMinutemen, afSynths, aiPlan)
    if id <= 0
        Debug.MessageBox("(Liberation refused. Not enough soldiers, or a battle is under way there.)")
        return
    endif
    Debug.MessageBox("(Liberation of " + DPLC:Plugin.NodeName(node) + " under way, #" + id + ", " + DPLC:Plugin.PlanName(aiPlan) + ".)")
EndFunction

string Function OperationText(int aiBattle, string asWhat, int aiZone, int aiPlan) global
    if aiBattle <= 0
        return "C.H.A.S.E.: " + asWhat + " refused. Not enough soldiers, or it is already under way."
    endif
    return asWhat + " on " + DPLC:Plugin.ZoneName(aiZone) + " under way (#" + aiBattle + ", " + DPLC:Plugin.PlanName(aiPlan) + ")."
EndFunction

int Function NearestEnemyZone() global
    Actor player = Game.GetPlayer()
    return DPLC:Plugin.NearestZone(player.GetPositionX(), player.GetPositionY(), true)
EndFunction

; Orders to the newest battle under way (by radio: they arrive after a delay).
Function OrderPlanNow(int aiPlan) global
    int battle = DPLC:Plugin.LatestBattle()
    if battle <= 0 || !DPLC:Plugin.OrderPlan(battle, aiPlan)
        Debug.MessageBox("C.H.A.S.E.: No battle under way.")
        return
    endif
    Debug.MessageBox("Orders sent to #" + battle + ": " + DPLC:Plugin.PlanName(aiPlan) + ".")
EndFunction

Function RetreatNow() global
    int battle = DPLC:Plugin.LatestBattle()
    if battle <= 0 || !DPLC:Plugin.OrderRetreat(battle)
        Debug.MessageBox("C.H.A.S.E.: No battle under way.")
        return
    endif
    Debug.MessageBox("Retreat ordered for #" + battle + ".")
EndFunction

; 0 none, 1 Preston Garvey (morale), 2 Ronnie Shaw (artillery).
Function SetCommander(int aiCommander) global
    DPLC:Plugin.SetFieldCommander(aiCommander)
EndFunction

Function ReloadData() global
    if DPLC:Plugin.ReloadData()
        Debug.MessageBox("C.H.A.S.E.: Road data reloaded.")
    else
        Debug.MessageBox("C.H.A.S.E.: Reload failed. See F4SE/DPLC.log.")
    endif
EndFunction

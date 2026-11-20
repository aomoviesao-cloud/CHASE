Scriptname DPLC:Terminal extends ObjectReference
{Functions for the C.H.A.S.E. holotape's menu fragments (holotape only, no terminal
 furniture). The page texts (Gen. Chase's manual) are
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
; Checkpoint establishment runs exclusively through the construction-convoy pipeline
; (DPLC:HoloMenu.Run(0, 4) -> DPLC:Controller.HoloCheckpointHere). The legacy
; instant free-spawn helper EstablishCheckpointHere() has been removed.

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

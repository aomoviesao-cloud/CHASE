Scriptname DPLC:Debug Hidden
{Console test helpers. Work with only DPLC.dll + these compiled scripts installed,
 before any Creation Kit setup. Call from the console with cgf, e.g.
     cgf "DPLC:Debug.Status"
     cgf "DPLC:Debug.SendTestConvoy" "sanctuary" "castle"
     (wait a few hours with T)
     cgf "DPLC:Debug.Tick"
 See docs/TESTING.md.}

; Places a Fallout4.esm object (a pack-in, a static collection) 600 in front of the player,
; on the real ground, to see a ready-made set before it is used for posts. Again with the
; same id: the last one is taken away.
;     cgf "DPLC:Debug.Prefab" "0016997F"      (RECheckpointPackIn; the id as text: the console
;     reads 0x... numbers as 0)
Function Prefab(string asForm) global
    int aiForm = DPLC:Plugin.ParseFormId(asForm)
    DPLC:Controller ctl = Game.GetFormFromFile(0x00000F99, "DPLC.esp") as DPLC:Controller
    Actor player = Game.GetPlayer()
    ObjectReference last = None
    if ctl
        last = ctl.PDebugPrefab
    endif
    if last
        bool same = last.GetBaseObject() == Game.GetFormFromFile(aiForm, "Fallout4.esm")
        last.Disable()
        last.Delete()
        if ctl
            ctl.PDebugPrefab = None
        endif
        if same
            Debug.Notification("Prefab taken away.")
            return
        endif
    endif
    Form base = Game.GetFormFromFile(aiForm, "Fallout4.esm")
    if !base
        Debug.Notification("No such form in Fallout4.esm.")
        return
    endif
    float a = player.GetAngleZ()
    ObjectReference piece = player.PlaceAtMe(base, 1, false, true, true)
    if !piece
        Debug.Notification("It cannot be placed.")
        return
    endif
    piece.MoveTo(player, 600.0 * Math.Sin(a), 600.0 * Math.Cos(a), 0.0)
    piece.SetAngle(0.0, 0.0, a + 180.0)
    DPLC:Ground.Settle(piece, false)
    piece.Enable()
    if ctl
        ctl.PDebugPrefab = piece
    endif
    DPLC:Plugin.NoteDiagnostic("Debug prefab " + aiForm + " placed at " + (piece.GetPositionX() as int) + ", " + (piece.GetPositionY() as int) + ", " + (piece.GetPositionZ() as int))
    Debug.Notification("Prefab placed. The same command again takes it away.")
EndFunction

; Pumps the simulation to the current game time and shows every pending event.
; Without the Controller quest nothing else pumps it, so call this after waiting.
Function Tick() global
    DPLC:Plugin.Advance(Utility.GetCurrentGameTime())
    int count = DPLC:Plugin.EventCount()
    int i = 0
    while i < count
        int type = DPLC:Plugin.EventType(i)
        int convoy = DPLC:Plugin.EventCaravan(i)
        string text = ""
        if type == 0
            text = "Convoy #" + convoy + " departed"
        elseif type == 1
            text = DPLC:Plugin.EventMessage(i)
        elseif type == 2
            text = "Convoy #" + convoy + " repelled the ambush"
        elseif type == 3
            text = "Convoy #" + convoy + " RAIDED by " + DPLC:Plugin.EventFaction(i) + ", cargo at " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i))
        elseif type == 4
            text = "Convoy #" + convoy + " delivered to " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i))
        elseif type == 5
            text = "Convoy #" + convoy + " cancelled"
        elseif type == 6
            text = "Raided loot expired"
        elseif type >= 7 && type <= 10
            text = "Sector " + DPLC:Plugin.ZoneName(DPLC:Plugin.EventZone(i)) + " (event " + type + ", " + DPLC:Plugin.EventFaction(i) + ")"
        elseif type == 11 || (type >= 23 && type <= 31)
            text = "Post event " + type + " at " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " " + DPLC:Plugin.EventNote(i)
        elseif type >= 12 && type <= 15
            text = "Battle #" + DPLC:Plugin.EventBattle(i) + " (event " + type + ") " + DPLC:Plugin.EventNote(i)
        elseif type >= 16 && type <= 21
            text = "Settlement " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " (event " + type + ", " + DPLC:Plugin.EventFaction(i) + ")"
        elseif type == 22
            text = "Artillery fired (event 22) " + DPLC:Plugin.EventNote(i)
        elseif type >= 32
            text = "War event " + type + ": " + DPLC:Plugin.EventNote(i)
        else
            text = "DPLC event " + type
        endif
        Debug.Trace("DPLC event: " + text)
        Debug.Notification(text)
        i += 1
    endwhile
    if count > 0
        DPLC:Plugin.ClearEvents(count)
    else
        Debug.Notification("DPLC: no new events")
    endif
EndFunction

; Sends a convoy of vanilla items (no crate needed). Prints the id or error code.
Function SendTestConvoy(string asFrom = "sanctuary", string asTo = "castle") global
    if !DPLC:Plugin.Initialize()
        Debug.MessageBox("DPLC: plugin not loaded. Check F4SE/DPLC.log")
        return
    endif
    DPLC:Plugin.Advance(Utility.GetCurrentGameTime())  ; sync the clock first

    Form[] items = new Form[0]
    int[] counts = new int[0]
    AddTestItem(items, counts, 0x0001F276, 300)  ; 10mm rounds
    AddTestItem(items, counts, 0x00004822, 4)    ; 10mm pistol (WEAP "10mm")
    AddTestItem(items, counts, 0x00023736, 10)   ; Stimpak

    int id = DPLC:Plugin.Dispatch("Test convoy", asFrom, asTo, 0, 1, 10.0, items, counts)
    if id > 0
        Debug.MessageBox("Test convoy #" + id + " sent: " + asFrom + " -> " + asTo + "\n\n" + DPLC:Plugin.ConvoyReport())
    else
        Debug.MessageBox("Dispatch failed with error " + id)
    endif
EndFunction

Function AddTestItem(Form[] akItems, int[] aiCounts, int aiFormID, int aiCount) global
    Form f = Game.GetFormFromFile(aiFormID, "Fallout4.esm")
    if f
        akItems.Add(f)
        aiCounts.Add(aiCount)
    else
        Debug.Trace("DPLC: test item " + aiFormID + " not found, skipped")
    endif
EndFunction

; What the convoy crate's destination menu would show for a crate in asOrigin:
; slot count, the player's DPLC_DestinationSlots and each slot's name.
;     cgf "DPLC:Debug.CrateMenu" "sanctuary"
Function CrateMenu(string asOrigin = "sanctuary") global
    DPLC:Controller ctl = Game.GetFormFromFile(0x00000F99, "DPLC.esp") as DPLC:Controller
    ActorValue slotsAV = Game.GetFormFromFile(0x00001ED0, "DPLC.esp") as ActorValue
    if !ctl || !slotsAV
        Debug.MessageBox("DPLC: DPLC_Controller or DPLC_DestinationSlots not found in DPLC.esp")
        return
    endif
    int count = ctl.FillDestinationSlots(asOrigin)
    Actor player = Game.GetPlayer()
    player.SetValue(slotsAV, count as float)
    string text = "running " + ctl.IsRunning() + ", slots " + count + ", AV " + player.GetValue(slotsAV)
    int i = 0
    while i < ctl.DEST_SLOTS
        LocationAlias a = ctl.GetAlias(i + 1) as LocationAlias
        if !a
            text += "\nalias " + (i + 1) + ": none"
        elseif a.GetLocation()
            text += "\nalias " + (i + 1) + ": " + a.GetLocation().GetName()
        else
            text += "\nalias " + (i + 1) + ": empty"
        endif
        i += 1
    endwhile
    Debug.MessageBox(text)
EndFunction

; War layer tests. Events show up within a few seconds.
;     cgf "DPLC:Debug.ClearLair" "quincy_lair" 1   (1 = decisive: gunners rout)
;     cgf "DPLC:Debug.Attack" "quincy_lair"        (the lair respawned: counterattack)
;     cgf "DPLC:Debug.Garrison" "quincy" 5         (move 5 soldiers from the pool)
;     cgf "DPLC:Debug.War"
Function ClearLair(string asLair = "corvega_lair", bool abDecisive = false) global
    if !DPLC:Plugin.LairCleared(asLair, abDecisive)
        Debug.MessageBox("DPLC: " + asLair + " is not a lair with a sector, or it is already ours")
        return
    endif
    Debug.MessageBox(DPLC:Plugin.ThreatReport())
EndFunction

Function Attack(string asLair = "corvega_lair") global
    if !DPLC:Plugin.LairRespawned(asLair)
        Debug.MessageBox("DPLC: " + asLair + " is not ours, or is already under attack")
    endif
EndFunction

Function Garrison(string asZone = "corvega", float afTroops = 5.0) global
    float moved = DPLC:Plugin.AssignGarrison(DPLC:Plugin.FindZone(asZone), afTroops)
    Debug.MessageBox("Moved " + moved + " soldiers.\n\n" + DPLC:Plugin.WarReport())
EndFunction

Function War() global
    Debug.MessageBox(DPLC:Plugin.WarReport())
EndFunction

; Round 5 battles. Plans: 0 Frontal, 1 Flank, 2 Encircle, 3 Ambush, 4 Hit and run,
; 5 Feigned retreat, 6 Night raid, 7 Barrage, 8 Siege.
;     cgf "DPLC:Debug.Assault" "quincy" 10 1     (10 Minutemen, flank)
;     cgf "DPLC:Debug.Raid" "corvega" 6 4
;     cgf "DPLC:Debug.Spoil" "quincy" 8          (our sector under attack)
;     cgf "DPLC:Debug.Plan" 0 3                  (0 = newest battle; ambush)
;     cgf "DPLC:Debug.Retreat" 0
;     cgf "DPLC:Debug.Commander" 1               (0 none, 1 Preston, 2 Ronnie)
;     cgf "DPLC:Debug.Battles"
Function Assault(string asZone, float afMinutemen = 10.0, int aiPlan = 1) global
    int zone = DPLC:Plugin.FindZone(asZone)
    int id = DPLC:Plugin.OrderAssault(zone, afMinutemen, 0.0, aiPlan)
    if id <= 0
        Debug.MessageBox(Refused(zone))
        return
    endif
    Debug.MessageBox("Assault: battle #" + id + "\n\n" + DPLC:Plugin.BattleReport())
EndFunction

; Hand-made layouts for sites (option C): stand where a piece should go,
; facing its way, and run cgf "DPLC:Debug.SitePiece" "0016BD74" (a Fallout4.esm form).
; DPLC.log gets the line to paste into the site's "pieces" in data/DPLC/sites.json.
Function SitePiece(string asForm) global
    Actor player = Game.GetPlayer()
    string[] near = DPLC:Plugin.SitesNear(player.GetPositionX(), player.GetPositionY(), 6000.0)
    if near.Length == 0
        Debug.MessageBox("DPLC: no site within 6000.")
        return
    endif
    float[] info = DPLC:Plugin.SiteInfo(near[0])
    int dx = (player.GetPositionX() - info[0]) as int
    int dy = (player.GetPositionY() - info[1]) as int
    int rot = player.GetAngleZ() as int
    string line = "Site piece " + near[0] + ": [\"0x" + asForm + "\", " + dx + ", " + dy + ", " + rot + "]"
    DPLC:Plugin.NoteDiagnostic(line)
    Debug.Notification(DPLC:Plugin.SiteName(near[0]) + ": piece noted in DPLC.log")
EndFunction

; Why an operation was refused: unknown sector, ours already, or no soldiers.
string Function Refused(int aiZone) global
    if aiZone < 0
        return "Refused: no such sector (see cgf \"DPLC:Debug.War\")."
    endif
    Quest min02 = Game.GetFormFromFile(0x0003A457, "Fallout4.esm") as Quest  ; Taking Independence
    bool general = min02 && min02.GetStageDone(1000)
    string text = "Refused. Minutemen in the pool: " + (DPLC:Plugin.Manpower() as int) + " (need at least 1).\n"
    text += "General (Taking Independence done): " + general + ". Recruits come from owned settlements in roads.json, about once a minute.\n"
    text += "For a test: cgf \"DPLC:Debug.Troops\" 30\n\n"
    return text + DPLC:Plugin.WarReport()
EndFunction

; Why recruiting gives nothing: the General check and each settlement the network
; knows, written to DPLC.log and shown.
;     cgf "DPLC:Debug.Recruit"
Function Recruit() global
    Quest min02 = Game.GetFormFromFile(0x0003A457, "Fallout4.esm") as Quest
    string text = "Min02 found " + (min02 != None)
    if min02
        text += ", running " + min02.IsRunning() + ", completed " + min02.IsCompleted() + ", stage " + min02.GetStage() + ", stage1000 " + min02.GetStageDone(1000)
    endif
    DPLC:Plugin.NoteDiagnostic(text)
    int count = DPLC:Plugin.DestinationCount("")
    int i = 0
    while i < count
        string node = DPLC:Plugin.DestinationAt("", i)
        ObjectReference ref = Game.GetFormFromFile(DPLC:Plugin.NodeFormID(node), DPLC:Plugin.NodeFormFile(node)) as ObjectReference
        WorkshopScript ws = ref as WorkshopScript
        string line = node + ": ref " + (ref != None) + ", workshop " + (ws != None)
        if ws
            line += ", owned " + ws.OwnedByPlayer
        endif
        DPLC:Plugin.NoteDiagnostic(line)
        text += "\n" + line
        i += 1
    endwhile
    text += "\nManpower " + DPLC:Plugin.Manpower() + ", bonus " + DPLC:Plugin.RecruitBonus()
    DPLC:Plugin.NoteDiagnostic("manpower " + DPLC:Plugin.Manpower())
    Debug.MessageBox(text)
EndFunction

; CK part D: logs where the player stands as a road node position (one "MARK|" line
; in DPLC.log: id, x, y, z, worldspace form ID, cell name, facing) and shows it on
; screen. Stand in the middle of the road facing along it: the facing becomes the
; node's "heading" (the checkpoint set lines up with it).
;     cgf "DPLC:Debug.Mark" "sanctuary_bridge"
Function Mark(string asId = "spot") global
    Actor player = Game.GetPlayer()
    int world = 0
    if player.GetWorldSpace()
        world = player.GetWorldSpace().GetFormID()
    endif
    string cellName = ""
    if player.GetParentCell()
        cellName = player.GetParentCell().GetName()
    endif
    int x = player.GetPositionX() as int
    int y = player.GetPositionY() as int
    int z = player.GetPositionZ() as int
    int facing = player.GetAngleZ() as int
    DPLC:Plugin.NoteDiagnostic("MARK|" + asId + "|" + x + "|" + y + "|" + z + "|" + world + "|" + cellName + "|" + facing)
    if world != 0x3C
        Debug.MessageBox("DPLC: " + asId + " marked, but you are not outdoors in the Commonwealth.")
    else
        Debug.MessageBox("DPLC: " + asId + " marked at " + x + ", " + y + ", " + z + ", facing " + facing + ".")
    endif
EndFunction

; Enemy checkpoints (console tests): an enemy post now at a node (tier -1: by the
; faction's sector), or blow up our own post there.
;     cgf "DPLC:Debug.EnemyPost" "drumlin_diner" "gunners" 1
;     cgf "DPLC:Debug.Scuttle" "drumlin_diner"
Function EnemyPost(string asNode, string asFaction = "gunners", int aiTier = -1) global
    if DPLC:Plugin.AddEnemyPost(asNode, asFaction, aiTier)
        Debug.MessageBox("DPLC: " + asFaction + " post at " + DPLC:Plugin.NodeName(asNode) + ".")
    else
        Debug.MessageBox("DPLC: no post there (unknown node, a settlement or lair, or already held).")
    endif
EndFunction

Function Scuttle(string asNode) global
    if !DPLC:Plugin.ScuttleCheckpoint(asNode)
        Debug.MessageBox("DPLC: none of our posts at " + asNode + ".")
    endif
EndFunction

; Tuning the 3D checkpoint sets: reads the JSON files again (edit balance.json /
; roads.json in the game's Data\DPLC first) and puts the nearest set up anew.
;     cgf "DPLC:Debug.CheckpointSet"
Function CheckpointSet() global
    DPLC:Controller ctl = Game.GetFormFromFile(0x00000F99, "DPLC.esp") as DPLC:Controller
    if !ctl || !DPLC:Plugin.ReloadData()
        Debug.MessageBox("DPLC: reload failed. See F4SE/DPLC.log.")
        return
    endif
    ctl.ClearCheckpointSet()
    ctl.CheckCheckpointSet()
    Debug.Notification("DPLC: checkpoint set placed again.")
EndFunction

; Every workshop the game knows, written to DPLC.log (one "WS|" line each): ref form
; ID, location name, position, location form ID, worldspace form ID, owned. Used to
; put all settlements into roads.json.
;     cgf "DPLC:Debug.DumpWorkshops"
Function DumpWorkshops() global
    WorkshopParentScript wp = Game.GetFormFromFile(0x0002058E, "Fallout4.esm") as WorkshopParentScript
    if !wp
        Debug.MessageBox("DPLC: WorkshopParent not found")
        return
    endif
    int i = 0
    while i < wp.Workshops.Length
        WorkshopScript ws = wp.Workshops[i]
        if ws
            Location loc = ws.myLocation
            if !loc
                loc = ws.GetCurrentLocation()
            endif
            string name = ""
            int locID = 0
            if loc
                name = loc.GetName()
                locID = loc.GetFormID()
            endif
            int world = 0
            if ws.GetWorldSpace()
                world = ws.GetWorldSpace().GetFormID()
            endif
            DPLC:Plugin.NoteDiagnostic("WS|" + ws.GetFormID() + "|" + name + "|" + ws.GetPositionX() + "|" + ws.GetPositionY() + "|" + ws.GetPositionZ() + "|" + locID + "|" + world + "|" + ws.OwnedByPlayer)
        endif
        i += 1
    endwhile
    Debug.MessageBox("DPLC: " + wp.Workshops.Length + " workshops written to DPLC.log")
EndFunction

; Lair sweep (assault-taken lairs): is one pending, is the lair loaded, and sweep it
; now. The counts go to DPLC.log ("Sweep ...").
;     cgf "DPLC:Debug.Sweep" "corvega_lair"
Function Sweep(string asLair = "corvega_lair") global
    Location loc = Game.GetFormFromFile(DPLC:Plugin.NodeLocationID(asLair), DPLC:Plugin.NodeLocationFile(asLair)) as Location
    if !loc
        Debug.MessageBox("DPLC: " + asLair + " has no location in roads.json")
        return
    endif
    int[] targets = DPLC:Plugin.SweepTargets(loc)
    int k = 0
    while k < targets.Length
        Actor a = Game.GetForm(targets[k]) as Actor
        if a
            a.Kill()
        endif
        k += 1
    endwhile
    Debug.MessageBox(loc.GetName() + ": pending " + DPLC:Plugin.LairNeedsSweep(asLair) + ", loaded " + loc.IsLoaded() + ", cleared " + loc.IsCleared() + ", killed " + targets.Length + ". Details in DPLC.log.")
EndFunction

; A held lair waits for the automatic sweep again (as after an ordered assault).
;     cgf "DPLC:Debug.ArmSweep" "quincy_lair"
Function ArmSweep(string asLair = "quincy_lair") global
    Debug.MessageBox("Sweep armed for " + asLair + ": " + DPLC:Plugin.RequestSweep(asLair) + " (False = not a lair we hold)")
EndFunction

; Console tests only: soldiers into the pools without waiting.
;     cgf "DPLC:Debug.Troops" 30 0
Function Troops(float afMinutemen = 30.0, float afSynths = 0.0) global
    DPLC:Plugin.AddTroops(afMinutemen, afSynths)
    Debug.MessageBox(DPLC:Plugin.WarReport())
EndFunction

Function Raid(string asZone, float afMinutemen = 6.0, int aiPlan = 4) global
    int zone = DPLC:Plugin.FindZone(asZone)
    int id = DPLC:Plugin.OrderRaid(zone, afMinutemen, 0.0, aiPlan)
    if id <= 0
        Debug.MessageBox(Refused(zone))
        return
    endif
    Debug.MessageBox("Raid: battle #" + id)
EndFunction

Function Spoil(string asZone, float afMinutemen = 8.0) global
    int id = DPLC:Plugin.SpoilingAttack(DPLC:Plugin.FindZone(asZone), afMinutemen, 0.0)
    Debug.MessageBox("Spoiling attack: battle #" + id + " (0 = refused)")
EndFunction

Function Plan(int aiBattle = 0, int aiPlan = 1) global
    if aiBattle <= 0
        aiBattle = DPLC:Plugin.LatestBattle()
    endif
    Debug.MessageBox("Order " + DPLC:Plugin.PlanName(aiPlan) + " to #" + aiBattle + ": " + DPLC:Plugin.OrderPlan(aiBattle, aiPlan))
EndFunction

Function Retreat(int aiBattle = 0) global
    if aiBattle <= 0
        aiBattle = DPLC:Plugin.LatestBattle()
    endif
    Debug.MessageBox("Retreat #" + aiBattle + ": " + DPLC:Plugin.OrderRetreat(aiBattle))
EndFunction

Function Commander(int aiCommander = 1) global
    DPLC:Plugin.SetFieldCommander(aiCommander)
    Debug.MessageBox("Field commander set (" + aiCommander + "). Wounded: " + DPLC:Plugin.CommanderWounded())
EndFunction

Function Battles() global
    Debug.MessageBox(DPLC:Plugin.BattleReport())
EndFunction

; Settlements: occupied in our system only; settlers stay.
;     cgf "DPLC:Debug.SettlementAttack" "sanctuary"     (attack coming now: the menu)
;     cgf "DPLC:Debug.Occupy" "sanctuary"               (falls at once, to test liberating)
;     cgf "DPLC:Debug.Liberate" "sanctuary" 10 1        (10 Minutemen, flank)
;     cgf "DPLC:Debug.SettlementGarrison" "sanctuary" 5
;     cgf "DPLC:Debug.Uprising" "sanctuary"             (its settlers rise now, off-screen)
Function SettlementAttack(string asNode = "sanctuary") global
    if !DPLC:Plugin.AttackSettlement(asNode)
        Debug.MessageBox("DPLC: " + asNode + " is not a settlement node, is occupied or under attack already, or no enemy sector is active.")
    endif
EndFunction

Function Occupy(string asNode = "sanctuary") global
    if !DPLC:Plugin.AttackSettlement(asNode) || !DPLC:Plugin.WithdrawSettlement(asNode)
        Debug.MessageBox("DPLC: could not occupy " + asNode + ".")
        return
    endif
    Debug.MessageBox(DPLC:Plugin.WarReport())
EndFunction

Function Liberate(string asNode = "sanctuary", float afMinutemen = 10.0, int aiPlan = 1) global
    int id = DPLC:Plugin.OrderLiberation(asNode, afMinutemen, 0.0, aiPlan)
    if id <= 0
        Debug.MessageBox("Refused: " + asNode + " is not occupied, a battle is under way there, or no soldiers.\n\n" + DPLC:Plugin.WarReport())
        return
    endif
    Debug.MessageBox("Liberation: battle #" + id + "\n\n" + DPLC:Plugin.BattleReport())
EndFunction

Function Uprising(string asNode = "sanctuary") global
    if !DPLC:Plugin.SettlementUprising(asNode)
        Debug.MessageBox("DPLC: " + asNode + " is not occupied, or a battle is under way there.")
    endif
EndFunction

Function SettlementGarrison(string asNode = "sanctuary", float afTroops = 5.0) global
    float moved = DPLC:Plugin.AssignSettlementGarrison(asNode, afTroops)
    Debug.MessageBox("Moved " + moved + " soldiers.\n\n" + DPLC:Plugin.WarReport())
EndFunction

Function Status() global
    if !DPLC:Plugin.Initialize()
        Debug.MessageBox("DPLC: plugin not loaded. Check F4SE/DPLC.log")
        return
    endif
    Debug.MessageBox(DPLC:Plugin.ConvoyReport())
    Debug.MessageBox(DPLC:Plugin.StatsReport())
EndFunction

; The war's view of one place and why it is (or is not) cleared: who holds it, the game's
; cleared flag, the outdoor look, its sector, its leaders. Also written to DPLC.log.
;     cgf "DPLC:Debug.Place" "gunners_plaza"
Function Place(string asSite) global
    Debug.MessageBox(DPLC:Plugin.PlaceReport(asSite))
EndFunction

; Test of a place's 3D view on the screen (2026-12-05, the Places plan in 3D, not yet in the
; window): shows the place's biggest building model in a screen-attached renderer, turned
; afYaw degrees; abShow false takes it away. Every step is logged ("Plan3D: ..."). Try it
; with a save made first: if it is not safe on this build, it crashes here, not in play.
;     cgf "DPLC:Debug.Plan3D" "faneuil_hall" 30 true
;     cgf "DPLC:Debug.Plan3D" "faneuil_hall" 0 false
Function Plan3D(string asSite, float afYaw = 30.0, bool abShow = true) global
    Debug.Notification(DPLC:Plugin.Plan3DTest(asSite, afYaw, abShow))
EndFunction

; Lays out the camp aiMen of ours would make at a sector, whoever holds it, to judge the
; placing without winning the place first: the player is taken there first, and the camp is
; planned from what is loaded round him, the place's clutter taken away, as a real camp is.
; At a sector the enemy holds, our men stand among them. The same command again takes the last
; one away; CampClear takes it away; so does a load. Its reasons are in DPLC.log ("Camp plan
; ...", "Camp brief ...").
;     cgf "DPLC:Debug.Camp" "faneuil_hall" 10
;     cgf "DPLC:Debug.CampClear"
Function Camp(string asZone, int aiMen = 10) global
    DPLC:Controller ctl = Game.GetFormFromFile(0x00000F99, "DPLC.esp") as DPLC:Controller
    if !ctl
        Debug.Notification("DPLC: the Controller quest is not running.")
        return
    endif
    ClearCampPreview(ctl)
    int zone = DPLC:Plugin.FindZone(asZone)
    if zone < 0
        Debug.Notification("DPLC: no sector called " + asZone)
        return
    endif
    float[] at = DPLC:HolotapeUI.ZoneTargetPoint(ctl, zone)
    if at.Length < 3
        Debug.Notification("DPLC: no point known for " + asZone)
        return
    endif
    ObjectReference anchor = DPLC:WorldData.SetMarker(ctl, None)
    if !anchor
        return
    endif
    anchor.SetPosition(at[0], at[1], at[2])
    ; there first: the camp is planned from the references loaded round him
    Actor player = Game.GetPlayer()
    player.MoveTo(anchor, 0.0, -900.0, 0.0)
    int waited = 0
    while waited < 20 && !anchor.Is3DLoaded()
        Utility.Wait(0.25)
        waited += 1
    endwhile
    Utility.Wait(1.0)
    DPLC:Ground.Settle(anchor)
    float[] here = new float[3]
    here[0] = zone as float
    here[1] = at[0]
    here[2] = at[1]
    ctl.PDebugCampAt = here
    DPLC:AmbientWorld3D.CleanOrRestoreClutter(ctl, at[0], at[1], 3200.0, true, false)
    float[] plan = DPLC:Plugin.PlanCampPreview(zone, at[0], at[1], anchor.GetPositionZ(), aiMen)
    if plan.Length < 7 || plan[0] < 0.5
        ClearCampPreview(ctl)
        anchor.Delete()
        Debug.Notification("DPLC: no camp fits at " + asZone + " (see DPLC.log)")
        return
    endif
    anchor.SetPosition(plan[1], plan[2], plan[3])
    anchor.SetAngle(0.0, 0.0, plan[4])
    ObjectReference[] camp = new ObjectReference[0]
    camp.Add(anchor)
    ctl.PDebugCamp = camp  ; the same array: added to below
    ObjectReference[] watchPosts = new ObjectReference[0]
    ObjectReference[] workSpots = new ObjectReference[0]
    DPLC:AmbientWorld3D.PlacePlanned(anchor, DPLC:Plugin.HeldCampForms(), plan[5] as int, camp, watchPosts, workSpots, ctl.PCampLightsOn)
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    Actor[] men = new Actor[0]
    if soldier && aiMen > 0
        float[] spots = new float[0]
        int m = 0
        while m < aiMen && m < 20
            DPLC:Ground.AddSpot(spots, plan[1] + Utility.RandomFloat(-300.0, 300.0), plan[2] + Utility.RandomFloat(-300.0, 300.0), plan[3], Utility.RandomFloat(0.0, 360.0))
            m += 1
        endwhile
        men = DPLC:Ground.SpawnMen(soldier, spots, anchor)
    endif
    ctl.PDebugCampMen = men
    DPLC:Watch.Settle(ctl, anchor, men, watchPosts)
    DPLC:Plugin.NoteDiagnostic("Camp preview: " + DPLC:Plugin.ZoneName(zone) + ", " + camp.Length + " pieces, " + men.Length + " men, " + watchPosts.Length + " watch posts, " + workSpots.Length + " work spots")
    Debug.Notification("Camp preview at " + DPLC:Plugin.ZoneName(zone) + ": " + camp.Length + " pieces, " + men.Length + " men.")
EndFunction

; Who the man picked in the console is and which NPC his face is drawn from (also in DPLC.log).
; Click him with the console open, then:
;     cgf "DPLC:Debug.WhoIs"
Function WhoIs() global
    Actor who = Game.GetCurrentConsoleRef() as Actor
    if !who
        Debug.MessageBox("Click a man with the console open first.")
        return
    endif
    string line = DPLC:Plugin.DescribeBody(who)
    DPLC:Plugin.NoteDiagnostic("WhoIs: " + line)
    Debug.MessageBox(line)
EndFunction

Function CampClear() global
    DPLC:Controller ctl = Game.GetFormFromFile(0x00000F99, "DPLC.esp") as DPLC:Controller
    if ctl
        ClearCampPreview(ctl)
        Debug.Notification("Camp preview taken away.")
    endif
EndFunction

; Everything Camp placed, deleted (also on every load, with the rest of what the mod placed).
Function ClearCampPreview(DPLC:Controller ctl) global
    Actor[] men = ctl.PDebugCampMen
    int k = 0
    while k < men.Length
        if men[k]
            DPLC:Watch.Forget(ctl, men[k])
            DPLC:MoraleAndCrowd.Sandbox(ctl, men[k], false)  ; out of the collection, or it stays in the save
            men[k].DisableNoWait()
            men[k].Delete()
        endif
        k += 1
    endwhile
    ObjectReference[] camp = ctl.PDebugCamp
    k = 0
    while k < camp.Length
        if camp[k]
            camp[k].DisableNoWait()
            camp[k].Delete()
        endif
        k += 1
    endwhile
    ctl.PDebugCampMen = new Actor[0]
    ctl.PDebugCamp = new ObjectReference[0]
    DPLC:Watch.Prune(ctl)
    ; the clutter it took away put back, unless the place is ours (its own camp keeps it away)
    float[] at = ctl.PDebugCampAt
    if at.Length >= 3
        if DPLC:Plugin.ZoneGarrison(at[0] as int) < 1.0
            DPLC:AmbientWorld3D.CleanOrRestoreClutter(ctl, at[1], at[2], 3200.0, false, false)
        endif
        ctl.PDebugCampAt = new float[0]
    endif
EndFunction

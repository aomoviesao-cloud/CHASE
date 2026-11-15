Scriptname DPLC:Controller extends Quest
{Phase 1 game layer. One timer pumps the C++ simulation and reacts to its events:
 SOS flares and map markers, deliveries into workshops, and raided gear showing up
 on the raiders who took it. Attach to the DPLC_Controller quest (Start Game Enabled).}

Group Markers
    Static Property XMarkerHeading Auto Const Mandatory
    {Vanilla marker base (Auto-Fill). The SOS marker is placed from it at the first
     SOS and reused; quest objective 10 points at the alias that holds it.}
    ReferenceAlias Property SOSAlias Auto Const Mandatory
    Explosion Property RedFlareExplosion Auto Const
    {Optional. Red flare burst at the ambush: "ambush in progress".}
    Explosion Property GreenFlareExplosion Auto Const
    {Optional. Green flare burst when the convoy repels the attack: "route secure".
     Make it by duplicating the red flare explosion and recolouring its light and particles.}
    Sound Property RadioSOSSound Auto Const
EndGroup

Group Ambush
    ActorBase Property LvlRaider Auto Const Mandatory
    ActorBase Property LvlGunner Auto Const Mandatory
    ActorBase Property LvlSuperMutant Auto Const Mandatory
    ActorBase Property LvlConvoyGuard Auto Const Mandatory
    {Minutemen-style guard used to show the convoy in 3D.}
    ActorBase Property LvlBrahmin Auto Const Mandatory
    int Property AttackersMin = 3 Auto Const
    int Property AttackersMax = 6 Auto Const
    float Property EngageDistance = 4000.0 Auto Const
EndGroup

Group Loot
    Keyword Property ActorTypeHuman Auto Const Mandatory
    Keyword Property ActorTypeSuperMutant Auto Const Mandatory
    float Property LairScanRadius = 6000.0 Auto Const
EndGroup

Group War
    Message Property DPLC_ZoneAttackMenu Auto Const
    {Optional until CK round 1 is done. Text uses <Alias=WarSector>, %.0f (hold chance %)
     and %.1f (hours); buttons 0 Defend, 1 Withdraw. Without it attacks are only reported
     and the garrison defends.}
    Message Property DPLC_OrderConfirmMenu Auto Const
    {Optional until CK part C. Text uses <Alias=OrderLocation>, %.0f (troops) and %.0f
     (win chance %); buttons 0 Send, 1 Cancel. Without it orders go out at once.}
    Holotape Property DPLC_ChaseHolotape Auto Const
    {Optional until CK part C. Given to the player once.}
EndGroup

Group Tuning
    float Property TickSeconds = 5.0 Auto Const
    float Property FlareVisibleDistance = 12000.0 Auto Const
EndGroup

int Property SOS_OBJECTIVE = 10 AutoReadOnly
int TickTimer = 1 Const
int WorldAnchorID = 0x000250FE Const  ; SanctuaryWorkshopREF, persistent, in the Commonwealth
int TimeScaleID = 0x0000003A Const    ; GLOB TimeScale
int DEST_SLOT_FIRST_ALIAS = 1 Const   ; see "crate menus" below
int Property DEST_SLOTS = 9 AutoReadOnly
int DEST_CHOSEN_ALIAS = 10 Const

; Bump whenever DPLC.esp changes this quest's aliases, objectives or stages. A running
; quest never picks those up, so an older save restarts the quest once on load
; (the simulation itself lives in DPLC.dll and the co-save and is not touched).
int Property QUEST_VERSION = 9 AutoReadOnly  ; 9: CK part Q (Fleeing 22 with DPLC_RunOff); 8: CK part P (DPLC_CheckpointMenu property); 7: CK part M (BarricadeSpot 20, Barricaders 21 with DPLC_HoldBarricade); 6: CK parts J-L (GarrisonMenu property, ArmyMarker1-3 (17-19), objective 50); 2: DestSlot1..9, DestChosen; 3: WarSector (ID 11); 4: OccupiedWorkshops, DefendTarget, DefendLocation (12-14), objectives 20, 30; 5: OrderTarget, OrderLocation (15-16), objective 40
int RunningVersion = 0  ; QUEST_VERSION this save's running quest was started with

int EVENT_AMBUSH = 1 Const
int EVENT_REPELLED = 2 Const
int EVENT_RAIDED = 3 Const
int EVENT_DELIVERED = 4 Const
int EVENT_CANCELLED = 5 Const
int EVENT_ZONE_TAKEN = 7 Const
int EVENT_ZONE_ATTACKED = 8 Const
int EVENT_ZONE_HELD = 9 Const
int EVENT_ZONE_LOST = 10 Const
int EVENT_CHECKPOINT_LOST = 11 Const
int EVENT_BATTLE_STARTED = 12 Const
int EVENT_BATTLE_REPORT = 13 Const
int EVENT_BATTLE_ENDED = 14 Const
int EVENT_COMMANDER_WOUNDED = 15 Const
int EVENT_SETTLEMENT_ATTACKED = 16 Const
int EVENT_SETTLEMENT_HELD = 17 Const
int EVENT_SETTLEMENT_OCCUPIED = 18 Const
int EVENT_SETTLEMENT_LIBERATED = 19 Const
int EVENT_SETTLEMENT_UPRISING = 20 Const
int EVENT_UPRISING_CRUSHED = 21 Const
int EVENT_ARTILLERY_FIRED = 22 Const
int EVENT_CHECKPOINT_MOTHBALLED = 23 Const
int EVENT_CHECKPOINT_REMANNED = 24 Const
int EVENT_CHECKPOINT_BUILDING = 25 Const
int EVENT_CHECKPOINT_BUILT = 26 Const
; A gun shell is this much steel at the artillery node's workbench (The Castle).
int SHELL_STEEL = 5 Const
int STEEL_ID = 0x000731A4 Const
int BATTLE_SETTLEMENT_DEFENSE = 5 Const
int BATTLE_LIBERATION = 6 Const
int BATTLE_UPRISING = 7 Const
int BATTLE_POST_ASSAULT = 8 Const
int BATTLE_DIVERSION = 9 Const
; Enemy checkpoints and feints (v14).
int EVENT_ENEMY_POST_BUILT = 27 Const
int EVENT_ENEMY_POST_GONE = 28 Const
int EVENT_CHECKPOINT_CAPTURED = 29 Const
int EVENT_CHECKPOINT_SCUTTLED = 30 Const
int EVENT_DIVERSION_DRAWN = 31 Const
int EVENT_ZONE_REINFESTED = 32 Const
int EVENT_MARCH_ARRIVED = 33 Const
int EVENT_SOLDIER_PROMOTED = 34 Const  ; war layer 2 (2026-11-11)
int EVENT_SOLDIER_FELL = 35 Const
int EVENT_SPY_REPORT = 36 Const
int EVENT_SPY_CAUGHT = 37 Const
int EVENT_ENEMY_SPY_CAUGHT = 38 Const
int EVENT_DAILY_REPORT = 39 Const
int EVENT_FRONT_ORDER = 40 Const
int EVENT_ENEMY_RELIEF = 41 Const     ; relief armies, feints (2026-11-11)
int EVENT_FEINT_REVEALED = 42 Const
int EVENT_SITE_GREW = 43 Const        ; sites (2026-11-12)
int EVENT_SITE_LOST = 44 Const
int EVENT_SITE_TAKEN = 45 Const       ; empty places taken, encirclement (2026-11-15)
int EVENT_ENCIRCLEMENT = 46 Const

int WAR_SECTOR_ALIAS = 11 Const  ; location alias the attack menu prints
int OCCUPIED_ALIAS = 12 Const          ; ref collection: workshops of occupied settlements
int DEFEND_TARGET_ALIAS = 13 Const     ; workshop of the settlement the player defends
int DEFEND_LOCATION_ALIAS = 14 Const   ; its name in "Defend <Alias=DefendLocation>"
int ORDER_TARGET_ALIAS = 15 Const     ; holotape: the chosen target's marker (CK part C)
int ORDER_LOCATION_ALIAS = 16 Const   ; its name in "<Alias=OrderLocation>"
int LIBERATE_OBJECTIVE = 20 Const
int DEFEND_OBJECTIVE = 30 Const
int ORDER_OBJECTIVE = 40 Const
int ARMY_MARKER_FIRST_ALIAS = 17 Const  ; ArmyMarker1..3 (17-19, CK part L)
int ARMY_MARKER_COUNT = 3 Const
int ARMY_OBJECTIVE = 50 Const           ; "Our army on the march" (CK part L)
float ARMY_MARKER_NEAR = 10000.0 Const  ; no army marker this close to the player
int RECRUIT_EVERY_TICKS = 12 Const
int TicksToRecruit = 0
float LastTickGameTime = 0.0  ; game days at the last tick
; Vanilla Minutemen quests (read only): recruiting starts when the player is General,
; checked the way the game itself does (QF_RR01: "Min02.GetStageDone(1000) ; PC is
; general of Minutemen", end of Taking Independence); later milestones add half each.
; IDs checked against the quest names in Fallout4.esm + its strings file.
int MIN02_TAKING_INDEPENDENCE = 0x0003A457 Const
int MIN02_GENERAL_STAGE = 1000 Const
int MIN03_OLD_GUNS = 0x000AA778 Const
int MINDEFENDCASTLE_DEFEND_THE_CASTLE = 0x000BDB04 Const
int INST308_NUCLEAR_FAMILY = 0x000BAD00 Const  ; the player becomes Director

; The one ambush currently marked on the map (Phase 1 tracks the latest SOS).
ObjectReference SOSMarker  ; placed at the first SOS, then moved for every later one
int ActiveSOS = 0
string ActiveSOSFaction = ""
bool ActiveSOSGlowing = false  ; a Glowing One leads the creatures
bool ActiveSOSMarch = false    ; the convoy is an army on the march: soldiers, no Brahmin
bool ActiveSOSEngaged = false
Actor[] SpawnedAttackers
Actor[] SpawnedConvoy

; ---------------------------------------------------------------- startup

Event OnQuestInit()
    RunningVersion = QUEST_VERSION
    RegisterForRemoteEvent(Me(), "OnPlayerLoadGame")
    if ActiveSOS != 0 && SOSMarker
        ; Restarted by an update (RestartForUpdate): stopping cleared the alias and objective.
        SOSAlias.ForceRefTo(SOSMarker)
        SetObjectiveDisplayed(SOS_OBJECTIVE, true, false)
    endif
    Boot()
EndEvent

Event Actor.OnPlayerLoadGame(Actor akSender)
    if RunningVersion != QUEST_VERSION
        RestartForUpdate()
        return  ; OnQuestInit boots it again
    endif
    Boot()
EndEvent

; Stop and start this quest so it gets the aliases and objectives of the new DPLC.esp.
; Script variables (the active SOS, spawned actors) survive the restart.
Function RestartForUpdate()
    Debug.Trace("DPLC: quest version " + RunningVersion + " -> " + QUEST_VERSION + ", restarting DPLC_Controller")
    Stop()
    int waited = 0
    while !IsStopped() && waited < 50
        Utility.Wait(0.1)
        waited += 1
    endwhile
    if !Start()
        Debug.Trace("DPLC: DPLC_Controller did not restart")
        Debug.Notification("DPLC: update failed to restart the quest. See log.")
    endif
EndFunction

; The war map shows the places the Pip-Boy shows (seen in game 2026-11-14: the Prydwen
; and the Institute after they were destroyed, three USS Constitutions, places never
; found), and those the game has cleared as nobody's. Their map markers and Locations
; are looked over in a thread of its own after a load and when the map page opens;
; until then all are shown, as their own people hold them.
bool ScanningMarkers = false

float LastMarkerScan = -1000.0

Function ScanMapMarkers()
    if !ScanningMarkers
        ScanningMarkers = true
        LastMarkerScan = Utility.GetCurrentRealTime()
        CallFunctionNoWait("ScanMapMarkersNow", new Var[0])
    endif
EndFunction

Function ScanMapMarkersNow()
    int n = DPLC:Plugin.SiteCount()
    int start = 0
    while start < n
        int[] ids = DPLC:Plugin.SiteMarkerIds(start)
        if ids.Length == 0
            start = n
        else
            int[] seen = new int[ids.Length]
            int[] gone = new int[ids.Length]  ; off: the place moved on or is gone (holds no ground)
            int k = 0
            while k < ids.Length
                seen[k] = 1
                if ids[k] != 0
                    ObjectReference m = Game.GetFormFromFile(ids[k], "Fallout4.esm") as ObjectReference
                    if m && m.IsDisabled()
                        seen[k] = 0
                        gone[k] = 1
                    elseif m && !m.IsMapMarkerVisible()
                        seen[k] = 0  ; not found yet: hidden, but its people are there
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
    ScanFootholds()
    ; Ironsides (IronsidesREF) dead: the player sided with the scavengers, his crew is gone
    Actor ironsides = Game.GetFormFromFile(0x099601, "Fallout4.esm") as Actor
    DPLC:Plugin.SetNativeGone("ironsides", ironsides && ironsides.IsDead())
    ScanningMarkers = false
    ; the map open meanwhile was drawn from what was known before: again, now
    if WindowScreen == WINDOW_MAP && UI.IsMenuOpen(WINDOW_MENU)
        WindowRender()
    endif
EndFunction

; Camps another mod gives the Minutemen (You and What Army 2's waystations): ours while
; the game has their enable marker on, as the player rebuilds the Minutemen.
Function ScanFootholds()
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

Function Boot()
    if !DPLC:Plugin.Initialize()
        Debug.Trace("DPLC: C.H.A.S.E. failed to initialize. See F4SE/DPLC.log")
        return
    endif
    RegisterForRemoteEvent(Me(), "OnLocationChange")  ; lairs, see below
    ScanningMarkers = false  ; a scan saved half done
    ScanMapMarkers()
    NoteMods()
    CheckModGates()
    RefreshOccupied()  ; map marker names are not saved by the game
    if OccupiedNode == ""
        ReleaseSettlement()  ; settlers or turrets left locked up by a fight cut short
    endif
    SweepDiagDone = false  ; log a waiting lair again after each load
    DefendRescan = true
    if DefendNode != "" && !DefendEngaged && DPLC:Plugin.SettlementUnderAttack(DefendNode)
        string node = DefendNode
        StartDefense(node, NodeLocation(node))  ; aliases are empty after a quest restart
    endif
    ClearCheckpointSet()  ; a set left from before the save; the next tick places it again
    ClearDistantBattle()
    EndBattle3D(true)  ; a 3D battle ends with the load (the simulation fights on)
    ClearFallBackGoals()
    HideHeld()
    HideLyingLow()
    HideCamp()
    if AgentActor
        AgentActor.Delete()
        AgentActor = None
        AgentZone = ""
    endif
    LowerBarricade()
    HideMarchers()
    int h = 0
    while HandOver && h < HandOver.Length
        if HandOver[h]
            HandOver[h].Delete()
        endif
        h += 1
    endwhile
    HandOver = new Actor[0]
    ClearDead3D(Me())
    UpdateRecruitment()  ; owned settlements are not saved: known before any holotape order
    TicksToRecruit = RECRUIT_EVERY_TICKS
    GiveHolotape()
    WindowSetup()  ; custom menus and key registrations are not saved
    StartTimer(TickSeconds, TickTimer)
EndFunction

; Gunners Plaza is the Gunners' main base, unless Sim
; Settlements 2 Chapter 2 or later is installed (that mod uses the place). A sector
; with "skipWith": "Plugin.esm" (that plugin loaded) or "Plugin.esm|0xID" (that
; record loaded) in zones.json is left out; checked on every load, so adding or
; removing the mod takes effect. SS2 Chapter 2 is its own SS2_XPAC_Chapter2.esm,
; and Chapter 3 needs it as a master.
Function CheckModGates()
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

; Other mods DPLC will work with (docs/DESIGN.md); Phase 1 only logs them.
Function NoteMods()
    string[] plugins = new string[4]
    plugins[0] = "Unofficial Fallout 4 Patch.esp"
    plugins[1] = "W.A.T.Minutemen.esp"
    plugins[2] = "YouAndWhatArmy2.esm"
    plugins[3] = "SS2.esm"
    int i = 0
    while i < plugins.Length
        if Game.IsPluginInstalled(plugins[i])
            DPLC:Plugin.NoteMod(plugins[i])
        endif
        i += 1
    endwhile
EndFunction

Event OnTimer(int aiTimerID)
    if aiTimerID == GUNFIRE_TIMER
        FireDistantShot()
        return
    elseif aiTimerID == WINDOW_TIMER || aiTimerID == WINDOW_CHECK_TIMER
        WindowTimer(aiTimerID)
        return
    elseif aiTimerID != TickTimer
        return
    endif
    ; Recruiting is refreshed once a minute, and always before the simulation catches
    ; up on a jump in game time (waiting, sleeping, fast travel, the first tick after a
    ; load): otherwise those hours would be simulated with the old settlement count.
    ; Each part is timed (DPLC.log "Perf": a slow tick at once, a summary each minute).
    DPLC:Plugin.PerfStart()
    ReadPlayerSpot()
    float gameTime = Utility.GetCurrentGameTime()
    TicksToRecruit -= 1
    if TicksToRecruit <= 0 || (gameTime - LastTickGameTime) * 24.0 > 0.5
        UpdateRecruitment()
        CheckVacantLairs()
        TicksToRecruit = RECRUIT_EVERY_TICKS
        DPLC:Plugin.PerfMark("minute")
    endif
    LastTickGameTime = gameTime
    DPLC:Plugin.Advance(gameTime)
    DPLC:Plugin.PerfMark("Advance")
    ProcessEvents()
    DPLC:Plugin.PerfMark("Events")
    UpdateActiveSOS()
    DPLC:Plugin.PerfMark("SOS")
    CheckLairs()
    DPLC:Plugin.PerfMark("Lairs")
    Actor tickPlayer = Me()
    if TickOutdoors && Battle3DId == 0
        CheckAreaClear(tickPlayer)
    endif
    DPLC:Plugin.PerfMark("AreaClear")
    CheckRoadLoot()
    DPLC:Plugin.PerfMark("RoadLoot")
    CheckSweep()
    DPLC:Plugin.PerfMark("Sweep")
    CheckOccupied()
    DPLC:Plugin.PerfMark("Occupied")
    CheckDefense()
    DPLC:Plugin.PerfMark("Defense")
    CheckAutoCheckpoint()
    DPLC:Plugin.PerfMark("AutoCheckpoint")
    CheckSupplyRuns()
    DPLC:Plugin.PerfMark("SupplyRuns")
    CheckCheckpointSet()
    DPLC:Plugin.PerfMark("CheckpointSet")
    CheckMarchers()
    DPLC:Plugin.PerfMark("Marchers")
    UpdateArmyMarkers()
    DPLC:Plugin.PerfMark("ArmyMarkers")
    CheckHeldSectors()
    DPLC:Plugin.PerfMark("HeldSectors")
    CheckRearCamps()
    DPLC:Plugin.PerfMark("RearCamps")
    CheckPlaces()
    DPLC:Plugin.PerfMark("Places")
    CheckDisguisedAgent()
    DPLC:Plugin.PerfMark("Agent")
    CheckLyingLow()
    CheckRaidWipeOut()
    DPLC:Plugin.PerfMark("LyingLow")
    CheckBattle3D()
    DPLC:Plugin.PerfMark("Battle3D")
    CheckDistantBattle()
    DPLC:Plugin.PerfMark("DistantBattle")
    DPLC:Plugin.PerfEnd()
    StartTimer(TickSeconds, TickTimer)
EndEvent

; ---------------------------------------------------------------- events

int SiteNotes = 0  ; site notices this tick

Function ProcessEvents()
    SiteNotes = 0
    int count = DPLC:Plugin.EventCount()
    int i = 0
    while i < count
        int type = DPLC:Plugin.EventType(i)
        int convoy = DPLC:Plugin.EventCaravan(i)
        if type == EVENT_AMBUSH
            if EndsInBatch(i, convoy, count)
                ; Started and over within this tick (sleeping, waiting, catching up
                ; after a load): report it, but do not flash the objective on and off.
                Debug.Notification(DPLC:Plugin.EventMessage(i))
            else
                OnAmbush(i, convoy)
            endif
        elseif type == EVENT_REPELLED
            if DPLC:Plugin.EventMarch(i)
                Debug.Notification("Army #" + convoy + " beat off the attack and marches on.")
            else
                Debug.Notification("Convoy #" + convoy + " repelled the attack and is moving again.")
            endif
            if convoy == ActiveSOS
                FireFlare(GreenFlareExplosion)
                ClearSOS(true)
            endif
        elseif type == EVENT_RAIDED
            string who = DPLC:Plugin.EventFaction(i)
            if DPLC:Plugin.EventMarch(i)
                Debug.Notification("Army #" + convoy + " was beaten on the march by the " + who + ".")
            elseif DPLC:Plugin.EventNodeId(i) == ""  ; creatures carry nothing off
                Debug.Notification("Convoy #" + convoy + " was overrun by " + who + ". The cargo lies on the road.")
            else
                Debug.Notification("Convoy #" + convoy + " was overrun. The " + who + " took the cargo.")
            endif
            if DPLC:Plugin.EventFlag(i)
                Debug.Notification("Convoy #" + convoy + "'s escort broke and ran.")
            endif
            ReturnSettlers(convoy, true)
            if convoy == ActiveSOS
                ClearSOS(false)
            endif
        elseif type == EVENT_DELIVERED
            ReturnSettlers(convoy, false)
            GiveToNode(DPLC:Plugin.EventNodeId(i), FormsOf(DPLC:Plugin.EventItemIDs(i)), DPLC:Plugin.EventCounts(i))
            Debug.Notification("Convoy #" + convoy + " delivered to " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + ".")
        elseif type == EVENT_CANCELLED
            ReturnSettlers(convoy, false)
            GiveToNode(DPLC:Plugin.EventNodeId(i), FormsOf(DPLC:Plugin.EventItemIDs(i)), DPLC:Plugin.EventCounts(i))
            Debug.Notification("Convoy #" + convoy + " returned its cargo.")
        elseif type >= EVENT_ZONE_TAKEN && type <= EVENT_COMMANDER_WOUNDED
            OnWarEvent(i, type)
        elseif type >= EVENT_SETTLEMENT_ATTACKED && type <= EVENT_UPRISING_CRUSHED
            OnSettlementEvent(i, type)
        elseif type == EVENT_ARTILLERY_FIRED
            OnArtilleryFired(i)
        elseif type == EVENT_CHECKPOINT_MOTHBALLED
            Debug.Notification("Roads quiet: " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " post unmanned.")
        elseif type == EVENT_CHECKPOINT_REMANNED
            Debug.Notification("Enemy back: " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " post manned again.")
        elseif type == EVENT_CHECKPOINT_BUILDING
            Debug.Notification("Convoy #" + convoy + " is building the checkpoint at " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + ".")
        elseif type == EVENT_CHECKPOINT_BUILT
            Debug.Notification("Checkpoint at " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " is ready.")
        elseif type >= EVENT_ENEMY_POST_BUILT && type <= EVENT_DIVERSION_DRAWN
            OnPostEvent(i, type)
        elseif type == EVENT_ZONE_REINFESTED
            Debug.Notification(DPLC:Plugin.ZoneName(DPLC:Plugin.EventZone(i)) + ": the " + DPLC:Plugin.EventFaction(i) + " are back.")
        elseif type == EVENT_SITE_TAKEN || type == EVENT_ENCIRCLEMENT
            Debug.Notification(DPLC:Plugin.EventNote(i))
        elseif type >= EVENT_SOLDIER_PROMOTED && type <= EVENT_SITE_LOST
            OnWar2Event(i, type)
        elseif type == EVENT_MARCH_ARRIVED
            string place = DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i))
            if DPLC:Plugin.EventBattle(i) > 0
                Debug.Notification("Army #" + convoy + " reached " + place + ". Battle #" + DPLC:Plugin.EventBattle(i) + " begins.")
            elseif DPLC:Plugin.EventFlag(i)
                Debug.Notification("Army #" + convoy + " reached " + place + ". Nobody there: the men hold it.")
            else
                Debug.Notification("Army #" + convoy + " reached " + place + ": nothing left to fight. The men go home.")
            endif
            HoloClearMarker()
            if convoy == VisibleMarch
                ; Seen in game 2026-11-08 (Kendall): the column vanished on arrival, in
                ; the middle of a fight. It now joins the 3D battle (StartBattle3D).
                HandOver = Marchers
                Marchers = new Actor[0]
                VisibleMarch = 0
            endif
        endif
        i += 1
    endwhile
    if count > 0
        DPLC:Plugin.ClearEvents(count)
    endif
EndFunction

; True if a later event in the same batch already settles this convoy's ambush.
bool Function EndsInBatch(int aiFrom, int aiConvoy, int aiCount)
    int j = aiFrom + 1
    while j < aiCount
        int type = DPLC:Plugin.EventType(j)
        if (type == EVENT_REPELLED || type == EVENT_RAIDED) && DPLC:Plugin.EventCaravan(j) == aiConvoy
            return true
        endif
        j += 1
    endwhile
    return false
EndFunction

; ---------------------------------------------------------------- crate menus
; Location aliases on this quest, by alias ID (creation order after SOSTarget = 0):
; DestSlot1..DestSlot9 = 1..9, DestChosen = 10. The convoy crate's menus print them
; with <Alias=DestSlotN> / <Alias=DestChosen>, so the list follows roads.json (and
; later, which settlements are still held) with no Creation Kit change. Messages
; read the quest's stored alias text, so every fill also calls SetAliasText.

; Fills the destination slots for a crate standing in asOrigin; returns how many
; settlements are listed (at most DEST_SLOTS).
int Function FillDestinationSlots(string asOrigin)
    int count = DPLC:Plugin.DestinationCount(asOrigin)
    if count > DEST_SLOTS
        count = DEST_SLOTS
    endif
    int missing = 0
    int i = 0
    while i < DEST_SLOTS
        LocationAlias slot = GetAlias(DEST_SLOT_FIRST_ALIAS + i) as LocationAlias
        Location loc = None
        if i < count
            loc = NodeLocation(DPLC:Plugin.DestinationAt(asOrigin, i))
        endif
        if !slot
            if i < count
                missing += 1
            endif
        elseif loc
            slot.ForceLocationTo(loc)
            if !DPLC:Plugin.SetAliasText(self, DEST_SLOT_FIRST_ALIAS + i, loc)
                missing += 1
            endif
        else
            slot.Clear()
            DPLC:Plugin.SetAliasText(self, DEST_SLOT_FIRST_ALIAS + i, None)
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

Function SetChosenDestination(string asNode)
    LocationAlias chosen = GetAlias(DEST_CHOSEN_ALIAS) as LocationAlias
    if !chosen
        return
    endif
    Location loc = NodeLocation(asNode)
    if loc
        chosen.ForceLocationTo(loc)
    else
        chosen.Clear()
    endif
    DPLC:Plugin.SetAliasText(self, DEST_CHOSEN_ALIAS, loc)
EndFunction

Location Function NodeLocation(string asNode)
    string file = DPLC:Plugin.NodeLocationFile(asNode)
    if file == ""
        return None
    endif
    return Game.GetFormFromFile(DPLC:Plugin.NodeLocationID(asNode), file) as Location
EndFunction

; The workshop or container a node's "form" in roads.json points at, looked up by the
; engine itself.
ObjectReference Function NodeRef(string asNode)
    string file = DPLC:Plugin.NodeFormFile(asNode)
    if file == ""
        return None
    endif
    return Game.GetFormFromFile(DPLC:Plugin.NodeFormID(asNode), file) as ObjectReference
EndFunction

Function GiveToNode(string asNode, Form[] akItems, int[] aiCounts)
    ObjectReference target = NodeRef(asNode)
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

; ---------------------------------------------------------------- SOS

Function OnAmbush(int i, int aiConvoy)
    float[] pos = DPLC:Plugin.EventPosition(i)
    if pos.Length < 3
        return
    endif
    if ActiveSOS != 0 && ActiveSOSEngaged
        ; The player is already fighting another ambush: just report this one.
        Debug.Notification(DPLC:Plugin.EventMessage(i))
        return
    endif
    ; SetPosition never changes cells, so first bring the marker into the Commonwealth
    ; next to a persistent vanilla reference (placing it there the first time).
    ObjectReference anchor = Game.GetFormFromFile(WorldAnchorID, "Fallout4.esm") as ObjectReference
    if !anchor
        Debug.Trace("DPLC: world anchor not found; SOS marker not placed")
        Debug.Notification(DPLC:Plugin.EventMessage(i))
        return
    endif

    CleanupSpawns()
    ActiveSOS = aiConvoy
    ActiveSOSFaction = DPLC:Plugin.EventFaction(i)
    ActiveSOSGlowing = DPLC:Plugin.EventFlag(i)
    ActiveSOSMarch = DPLC:Plugin.EventMarch(i)
    if ActiveSOSGlowing
        Debug.Notification("Convoy #" + aiConvoy + ": a Glowing One is with them!")
    endif
    ActiveSOSEngaged = false

    if SOSMarker
        SOSMarker.MoveTo(anchor)
    else
        SOSMarker = anchor.PlaceAtMe(XMarkerHeading, 1, true)
    endif
    SOSMarker.SetPosition(pos[0], pos[1], pos[2])
    SOSAlias.ForceRefTo(SOSMarker)
    SetObjectiveDisplayed(SOS_OBJECTIVE, true, true)

    ; The caravan holds long enough for the player to run there (scaled by escort
    ; strength). Indoors the distance is unknown and the plugin uses a default.
    Actor player = Me()
    float distance = -1.0
    if player.GetWorldSpace() == SOSMarker.GetWorldSpace()
        distance = player.GetDistance(SOSMarker)
    endif
    float timescale = 20.0
    GlobalVariable ts = Game.GetFormFromFile(TimeScaleID, "Fallout4.esm") as GlobalVariable
    if ts
        timescale = ts.GetValue()
    endif
    DPLC:Plugin.SetSOSDistance(aiConvoy, distance, timescale)

    if RadioSOSSound
        RadioSOSSound.Play(Me())
    endif
    Debug.MessageBox(DPLC:Plugin.EventMessage(i))

    FireFlare(RedFlareExplosion)
EndFunction

; Flares are only fired where the player could actually see them.
Function FireFlare(Explosion akFlare)
    if akFlare && Me().GetDistance(SOSMarker) < FlareVisibleDistance
        SOSMarker.PlaceAtMe(akFlare)
    endif
EndFunction

; Spawns the 3D fight when the player arrives, then watches for its end.
Function UpdateActiveSOS()
    if ActiveSOS == 0
        return
    endif
    Actor player = Me()

    if !ActiveSOSEngaged
        ; Flat distance: the spot's height comes from the road node and may be off
        ; until the player is there (SpawnFight puts it on the ground).
        float dx = TickX - SOSMarker.GetPositionX()
        float dy = TickY - SOSMarker.GetPositionY()
        if player.GetWorldSpace() == SOSMarker.GetWorldSpace() && Math.Sqrt(dx * dx + dy * dy) <= EngageDistance && DPLC:Plugin.PlayerEngaged(ActiveSOS)
            ActiveSOSEngaged = true
            SpawnFight()
        endif
        return
    endif

    ; Engaged: decide the outcome from the living actors.
    ; A convoy is lost with its Brahmin, an army when none of its men is left.
    bool brahminAlive = false
    int k = 0
    while k < SpawnedConvoy.Length
        if SpawnedConvoy[k] && !SpawnedConvoy[k].IsDead() && (ActiveSOSMarch || SpawnedConvoy[k].GetActorBase() == LvlBrahmin)
            brahminAlive = true
        endif
        k += 1
    endwhile
    if !brahminAlive
        DPLC:Plugin.ResolveByPlayer(ActiveSOS, false, 0.0)
        return  ; the Raided event clears the SOS
    endif

    UpdateSOSMorale()
    int alive = StillFighting(SpawnedAttackers, SOSMarker, SOSBroken, FLEE_SOS)
    if alive == 0
        if SOSBroken
            CountEscapees(SpawnedAttackers, SOSMarker, ActiveSOSFaction)
        endif
        ; Survival scales with how many guards made it.
        int guardsAlive = 0
        int guards = 0
        k = 0
        while k < SpawnedConvoy.Length
            if SpawnedConvoy[k] && SpawnedConvoy[k].GetActorBase() != LvlBrahmin
                guards += 1
                if !SpawnedConvoy[k].IsDead()
                    guardsAlive += 1
                endif
            endif
            k += 1
        endwhile
        float survival = 1.0
        if guards > 0
            survival = 0.7 + 0.3 * (guardsAlive as float / guards as float)
        endif
        DPLC:Plugin.ResolveByPlayer(ActiveSOS, true, survival)
    endif
EndFunction

; ---------------------------------------------------------------- armies on the march in 3D
; An army near the player (MARCH_SHOW) is seen on the road: up to MARCH_MAX of its
; Minutemen walk toward the next crossroads on its route (PathToReference, started
; without waiting). Deleted when he is far (MARCH_HIDE), when it is ambushed (the SOS
; fight has its own) and when it arrives (the battle has its own).
float MARCH_SHOW = 5000.0 Const
float MARCH_HIDE = 8000.0 Const
int MARCH_MAX = 8 Const
int VisibleMarch = 0
Actor[] Marchers
Actor[] HandOver   ; the column that just arrived, waiting to join the 3D battle
ObjectReference MarchGoal
float MarchGoalX = 0.0
float MarchGoalY = 0.0

Function CheckMarchers()
    Actor player = Me()
    bool outdoors = TickOutdoors
    if VisibleMarch != 0
        float[] at = DPLC:Plugin.ConvoyPosition(VisibleMarch)
        bool gone = at.Length < 5 || !outdoors || (ActiveSOS == VisibleMarch && ActiveSOSEngaged)
        if !gone && PlayerDist(at[0], at[1]) > MARCH_HIDE
            gone = true
        endif
        if gone
            HideMarchers()
        elseif at[3] != MarchGoalX || at[4] != MarchGoalY
            MarchOn(at)  ; the next crossroads on its route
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
        if at.Length >= 5 && ids[i] != ActiveSOS && PlayerDist(at[0], at[1]) <= MARCH_SHOW
            ShowMarchers(ids[i], at)
            return
        endif
        i += 1
    endwhile
EndFunction

Function ShowMarchers(int aiMarch, float[] afAt)
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    DistantCursor = SetMarker(DistantCursor)
    if !soldier || !DistantCursor
        return
    endif
    DistantCursor.SetPosition(afAt[0], afAt[1], afAt[2])
    DistantCursor.MoveToNearestNavmeshLocation()
    int men = Math.Ceiling(DPLC:Plugin.ConvoyTroops(aiMarch))
    if men > MARCH_MAX
        men = MARCH_MAX
    endif
    Marchers = new Actor[0]
    int k = 0
    while k < men
        Actor man = DistantCursor.PlaceActorAtMe(soldier)
        if man
            man.MoveTo(DistantCursor, Utility.RandomFloat(-150.0, 150.0), Utility.RandomFloat(-150.0, 150.0), 0.0)
            Marchers.Add(man)
        endif
        k += 1
    endwhile
    VisibleMarch = aiMarch
    MarchGoalX = 0.0
    MarchGoalY = 0.0
    MarchOn(afAt)
EndFunction

; Points the column at the next crossroads and sets it walking.
Function MarchOn(float[] afAt)
    MarchGoal = SetMarker(MarchGoal)
    if !MarchGoal
        return
    endif
    MarchGoalX = afAt[3]
    MarchGoalY = afAt[4]
    MarchGoal.SetPosition(MarchGoalX, MarchGoalY, afAt[2])
    MarchGoal.MoveToNearestNavmeshLocation()
    Var[] args = new Var[2]
    args[0] = MarchGoal
    args[1] = 1.0
    int k = 0
    while k < Marchers.Length
        if Marchers[k] && !Marchers[k].IsDead() && !Marchers[k].IsInCombat()
            Marchers[k].CallFunctionNoWait("PathToReference", args)
        endif
        k += 1
    endwhile
EndFunction

Function HideMarchers()
    int k = 0
    while Marchers && k < Marchers.Length
        if Marchers[k]
            Marchers[k].Disable()
            Marchers[k].Delete()
        endif
        k += 1
    endwhile
    Marchers = new Actor[0]
    VisibleMarch = 0
EndFunction

; ---------------------------------------------------------------- held sectors in 3D
; A sector we hold looks held. When the player comes
; within HELD_SHOW of its lair (else its centre) and it has a garrison, up to HELD_MAX
; of those Minutemen stand there, at a camp with the flag and outposts across the
; sector (sandbag walls; the checkpoint pieces). All deleted when he is HELD_HIDE away, or on load.
float HELD_SHOW = 4000.0 Const
float HELD_HIDE = 7500.0 Const  ; outposts stand up to 2500 from the centre
int HELD_MAX = 10 Const
int HELD_POSTS = 4 Const
int HELD_PER_POST = 3 Const
float HELD_SNAP_MAX = 400.0 Const  ; an outpost spot that snaps farther than this is over water
float HELD_POST_GAP = 900.0 Const  ; outposts at least this far apart (and from the camp)
int HeldShown = -1
Actor[] HeldMen
ObjectReference[] HeldCamp
ObjectReference HeldAnchor
float HeldX = 0.0
float HeldY = 0.0

Function CheckHeldSectors()
    Actor player = Me()
    bool outdoors = TickOutdoors
    if HeldShown >= 0
        if !outdoors || DPLC:Plugin.ZoneGarrison(HeldShown) < 1.0 || !HeldAnchor || PlayerDist(HeldX, HeldY) > HELD_HIDE
            HideHeld()
        endif
        return
    endif
    if !outdoors || Battle3DId != 0
        return
    endif
    int zone = DPLC:Plugin.HeldZoneNear(TickX, TickY, HELD_SHOW)
    if zone >= 0
        ShowHeld(zone)
    endif
EndFunction

Function ShowHeld(int aiZone)
    DPLC:Plugin.NoteDiagnostic("Held sector placing: " + DPLC:Plugin.ZoneName(aiZone))
    float[] at = ZoneTargetPoint(aiZone)
    HeldAnchor = SetMarker(HeldAnchor)
    if at.Length < 3 || !HeldAnchor
        return
    endif
    HeldX = at[0]
    HeldY = at[1]
    HeldAnchor.SetPosition(at[0], at[1], at[2])
    HeldAnchor.MoveToNearestNavmeshLocation()
    HeldShown = aiZone
    HeldCamp = new ObjectReference[0]
    ; Seen in game 2026-11-12 (Mass Bay): the whole garrison stood in one spot. Now the
    ; main camp holds the flag and the men are shared among outposts spread across
    ; the sector (one more post for every HELD_PER_POST men, up to HELD_POSTS).
    float garrison = DPLC:Plugin.ZoneGarrison(aiZone)
    int posts = 1 + (garrison as int) / HELD_PER_POST
    if posts > HELD_POSTS
        posts = HELD_POSTS
    endif
    ObjectReference[] spots = new ObjectReference[1]
    spots[0] = HeldAnchor
    ; Seen 2026-11-13 (Back Street Apparel): our men took long to appear. They are put at
    ; the camp first; the outposts are found and built afterwards.
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    int men = Math.Ceiling(garrison)
    if men > HELD_MAX
        men = HELD_MAX
    endif
    HeldMen = new Actor[0]
    int m = 0
    while soldier && m < men
        Actor man = HeldAnchor.PlaceActorAtMe(soldier)
        if man
            man.MoveTo(HeldAnchor, Utility.RandomFloat(-400.0, 400.0), Utility.RandomFloat(-400.0, 400.0), 0.0)
            man.MoveToNearestNavmeshLocation()
            HeldMen.Add(man)
        endif
        m += 1
    endwhile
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
            ObjectReference spot = SetMarker(None)
            bool good = false
            int tries = 0
            while spot && !good && tries < 4
                float angle = turn + p * 360.0 / (posts - 1) + tries * 50.0
                float wantX = area[0] + reach * Math.Sin(angle)
                float wantY = area[1] + reach * Math.Cos(angle)
                spot.SetPosition(wantX, wantY, at[2])
                spot.MoveToNearestNavmeshLocation()
                good = FlatDistance(spot, wantX, wantY) <= HELD_SNAP_MAX
                ; not on top of another post (on a bridge they all snap to the same deck)
                int o = 0
                while good && o < spots.Length
                    good = spots[o].GetDistance(spot) >= HELD_POST_GAP
                    o += 1
                endwhile
                tries += 1
            endwhile
            if spot && good
                HeldCamp.Add(spot)
                spots.Add(spot)
            elseif spot
                spot.Delete()
            endif
            p += 1
        endwhile
    endif
    PlaceCampPiece(HeldAnchor, 0x0016BD74, 0.0, 260.0, 0.0)     ; the flag (checkpoint "Small post")
    int s = 0
    while s < spots.Length
        PlaceCampPiece(spots[s], 0x00072A0C, 220.0, 0.0, 90.0)    ; sandbag walls
        PlaceCampPiece(spots[s], 0x00072A0C, -220.0, 0.0, 90.0)
        s += 1
    endwhile
    ; then the men already standing at the camp walk to their outposts' places
    int k = 0
    while spots.Length > 1 && k < HeldMen.Length
        ObjectReference post = spots[k % spots.Length]
        if post != HeldAnchor && HeldMen[k]
            HeldMen[k].MoveTo(post, Utility.RandomFloat(-400.0, 400.0), Utility.RandomFloat(-400.0, 400.0), 0.0)
            HeldMen[k].MoveToNearestNavmeshLocation()
        endif
        k += 1
    endwhile
    ; Captives at work (2026-11-12): up to four, at the game's own work furniture
    ; (hammering, sweeping), harmless and out of their faction.
    int working = DPLC:Plugin.CaptivesIn(aiZone) as int
    if working > 4
        working = 4
    endif
    ActorBase prisoner = EnemyBase(DPLC:Plugin.ZoneFaction(aiZone))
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
            spot = HeldAnchor.PlaceAtMe(tool)
        endif
        Actor worker = HeldAnchor.PlaceActorAtMe(prisoner)
        if spot && worker
            spot.MoveTo(HeldAnchor, -450.0 + k * 300.0, -550.0, 0.0)
            spot.MoveToNearestNavmeshLocation()
            HeldCamp.Add(spot)
            worker.RemoveFromAllFactions()
            worker.SetValue(Game.GetAggressionAV(), 0.0)
            worker.SetValue(Game.GetConfidenceAV(), 0.0)
            worker.StopCombat()
            worker.MoveTo(spot)
            worker.SnapIntoInteraction(spot)
            HeldMen.Add(worker)
        elseif worker
            worker.Delete()
        endif
        k += 1
    endwhile
    DPLC:Plugin.NoteDiagnostic("Held sector shown: " + DPLC:Plugin.ZoneName(aiZone) + ", " + HeldMen.Length + " men, " + working + " captives at work")
EndFunction

Function PlaceCampPiece(ObjectReference akAt, int aiForm, float afX, float afY, float afRot)
    Form base = Game.GetFormFromFile(aiForm, "Fallout4.esm")
    if !base || !akAt
        return
    endif
    ObjectReference piece = akAt.PlaceAtMe(base)
    if piece
        piece.MoveTo(akAt, afX, afY, 0.0)
        float wantX = piece.GetPositionX()
        float wantY = piece.GetPositionY()
        piece.MoveToNearestNavmeshLocation()  ; seen 2026-11-11: sandbags floating on the water at the Riptide
        ; Seen 2026-11-13: sandbags in mid-air on the Riptide's deck (the nearest navmesh
        ; was a deck above). A piece that ends up far above or below its post goes.
        ; Seen 2026-11-13 on a bridge: both walls of a post were off the narrow deck,
        ; snapped back to its middle and stood one on the other across the way. A piece
        ; that the snap moved far from its place goes too.
        if Math.Abs(piece.GetPositionZ() - akAt.GetPositionZ()) > 150.0 || FlatDistance(piece, wantX, wantY) > 120.0
            piece.Delete()
            return
        endif
        piece.SetAngle(0.0, 0.0, afRot)
        HeldCamp.Add(piece)
    endif
EndFunction

Function HideHeld()
    int dead = DeadIn(HeldMen)  ; killed while the camp stood: the garrison loses them
    if dead > 0 && HeldShown >= 0
        DPLC:Plugin.MenKilled(HeldX, HeldY, dead as float)
    endif
    int k = 0
    while HeldMen && k < HeldMen.Length
        if HeldMen[k]
            HeldMen[k].Disable()
            HeldMen[k].Delete()
        endif
        k += 1
    endwhile
    k = 0
    while HeldCamp && k < HeldCamp.Length
        if HeldCamp[k]
            HeldCamp[k].Disable()
            HeldCamp[k].Delete()
        endif
        k += 1
    endwhile
    HeldMen = new Actor[0]
    HeldCamp = new ObjectReference[0]
    HeldShown = -1
EndFunction

; ---------------------------------------------------------------- battles in 3D
; An army that arrived fights in 3D when the player is
; there. While he is near (BATTLE3D_TAKE) an assault, raid, attack on a post or feint
; is taken out of the rounds: our Minutemen come in from his side, the enemy stands at
; the target (up to BATTLE3D_MAX each, the losses scaled to the real numbers), both
; sides with morale in 3D. All of theirs dead or run = won; all of ours = lost (or
; routed); walking away (BATTLE3D_LEAVE) hands the rest back to the rounds.
float BATTLE3D_TAKE = 4500.0 Const
float BATTLE3D_LEAVE = 8000.0 Const
int BATTLE3D_MAX = 9 Const
int Battle3DId = 0
string Battle3DFaction = ""
float Battle3DOurs = 0.0     ; the battle's real numbers when it was taken
float Battle3DEnemy = 0.0
Actor[] Our3D
Actor[] Enemy3D
Actor[] Dead3D               ; left lying until the player goes
bool Our3DBroken = false
bool Enemy3DBroken = false
float Battle3DOurSide = 0.0  ; heading from the target to where our men came in
ObjectReference Battle3DMarker

; Plans in 3D. Each plan places the men its own way and
; runs in timed phases (real seconds since the battle was taken). An enemy that has
; seen the plan often (BattlePlanInfo familiarity, or a trick that backfires) is
; READY: it answers the plan (a flank guard, an alert camp, no chase).
int PLAN_FRONTAL = 0 Const
int PLAN_FLANK = 1 Const
int PLAN_ENCIRCLE = 2 Const
int PLAN_AMBUSH = 3 Const
int PLAN_HITRUN = 4 Const
int PLAN_FEINT = 5 Const
int PLAN_NIGHT = 6 Const
int PLAN_SIEGE = 8 Const
float FLANK_DELAY = 30.0 Const
float AMBUSH_SPRING = 20.0 Const
float HITRUN_TIME = 60.0 Const
float FEINT_BACK = 20.0 Const
float FEINT_TURN = 40.0 Const   ; at the latest; sooner when the chasers reach the second line
float FEINT_RUN = 5200.0 Const  ; how far out the feint falls back (the second line waits at 2800-3300)
float SIEGE_SALLY = 60.0 Const
int Battle3DPlan = 0
int Battle3DShells = 0  ; Barrage: shells still to fall before our men go in
bool Battle3DReady = false
int Battle3DPhase = 0
float Battle3DStartTime = 0.0
float Battle3DLastSally = 0.0
Actor[] Reserve3D   ; held back: the flank group, the feint's second line

bool Function KindIn3D(int aiKind)
    return aiKind == 1 || aiKind == 2 || aiKind == BATTLE_POST_ASSAULT || aiKind == BATTLE_DIVERSION
EndFunction

; ---------------------------------------------------------------- a night raid lying low
; An army on a night raid that arrived by day waits for dark. Near it the player sees
; its men crouched LIE_LOW_DIST from the target on his side, keeping quiet (not
; aggressive). No smoke or gunfire meanwhile. If he opens fire near the target they
; go in at once (frontal, the night is lost); at dark they go in as planned. Either
; way these same men join the 3D fight (HandOver). Gone when he is LIE_LOW_HIDE away.
float LIE_LOW_SHOW = 4500.0 Const   ; = BATTLE3D_TAKE: whoever sees them is near enough for the fight
float LIE_LOW_HIDE = 7000.0 Const
float LIE_LOW_DIST = 2000.0 Const
float LIE_LOW_GO_IN = 2500.0 Const  ; the player fighting this close to the target
int LyingLowBattle = 0
float LyingLowX = 0.0
float LyingLowY = 0.0
Actor[] LyingLowMen
ObjectReference LyingLowAnchor

Function CheckLyingLow()
    if Battle3DId != 0
        return
    endif
    if LyingLowBattle != 0
        float[] s = DPLC:Plugin.BattleState(LyingLowBattle)
        if s.Length < 7
            ; settled (the player cleared it: they hold it now, the held camp shows them)
            int k = 0
            while LyingLowMen && k < LyingLowMen.Length
                if LyingLowMen[k] && !LyingLowMen[k].IsDead()
                    LyingLowMen[k].SetValue(Game.GetAggressionAV(), 1.0)
                    LyingLowMen[k].EvaluatePackage()  ; back to their own package: they stand up
                    Linger(LyingLowMen[k])  ; gone once out of his sight
                endif
                k += 1
            endwhile
            LyingLowMen = new Actor[0]
            LyingLowBattle = 0
        elseif s[6] < 0.5
            HandOverLyingLow()  ; dark: they go in
        elseif !TickOutdoors || PlayerDist(LyingLowX, LyingLowY) > LIE_LOW_HIDE
            HideLyingLow()
        elseif PlayerDist(LyingLowX, LyingLowY) <= LIE_LOW_GO_IN && Me().IsInCombat() && DPLC:Plugin.GoInNow(LyingLowBattle)
            Debug.Notification("The General went in. We follow!")
            HandOverLyingLow()
        endif
        return
    endif
    if !TickOutdoors
        return
    endif
    int[] ids = DPLC:Plugin.BattleIds()
    int i = 0
    while i < ids.Length
        float[] s = DPLC:Plugin.BattleState(ids[i])
        if s.Length >= 7 && s[6] > 0.5 && KindIn3D(s[2] as int) && PlayerDist(s[0], s[1]) <= LIE_LOW_SHOW
            ShowLyingLow(ids[i], s)
            return
        endif
        i += 1
    endwhile
EndFunction

Function ShowLyingLow(int aiBattle, float[] afState)
    LyingLowAnchor = SetMarker(LyingLowAnchor)
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    if !LyingLowAnchor || !soldier
        return
    endif
    LyingLowBattle = aiBattle
    LyingLowX = afState[0]
    LyingLowY = afState[1]
    float side = HeadingOf(TickX - LyingLowX, TickY - LyingLowY)  ; on the player's side
    LyingLowAnchor.SetPosition(LyingLowX + LIE_LOW_DIST * Math.Sin(side), LyingLowY + LIE_LOW_DIST * Math.Cos(side), TickZ)
    LyingLowAnchor.MoveToNearestNavmeshLocation()
    int cap = DPLC:Plugin.Battle3DMax()
    if cap < 4
        cap = BATTLE3D_MAX
    endif
    int count = Math.Ceiling(afState[3])
    if count > cap
        count = cap
    endif
    LyingLowMen = new Actor[0]
    ActorValue temper = Game.GetAggressionAV()
    int k = 0
    while k < count
        Actor man = LyingLowAnchor.PlaceActorAtMe(soldier)
        if man
            man.MoveTo(LyingLowAnchor, Utility.RandomFloat(-300.0, 300.0), Utility.RandomFloat(-300.0, 300.0), 0.0)
            man.MoveToNearestNavmeshLocation()
            man.SetValue(temper, 0.0)  ; they keep quiet; StartFighting makes them aggressive again
            man.StartSneaking()
            LyingLowMen.Add(man)
        endif
        k += 1
    endwhile
    DPLC:Plugin.NoteDiagnostic("Night raid lying low: battle " + aiBattle + ", " + LyingLowMen.Length + " men")
EndFunction

; Into the fight: CheckBattle3D starts it this tick and they join it first.
Function HandOverLyingLow()
    if !HandOver
        HandOver = new Actor[0]
    endif
    int k = 0
    while LyingLowMen && k < LyingLowMen.Length
        if LyingLowMen[k] && !LyingLowMen[k].IsDead()
            HandOver.Add(LyingLowMen[k])
        endif
        k += 1
    endwhile
    LyingLowMen = new Actor[0]
    LyingLowBattle = 0
EndFunction

Function HideLyingLow()
    int k = 0
    while LyingLowMen && k < LyingLowMen.Length
        if LyingLowMen[k]
            LyingLowMen[k].Disable()
            LyingLowMen[k].Delete()
        endif
        k += 1
    endwhile
    LyingLowMen = new Actor[0]
    LyingLowBattle = 0
EndFunction

Function CheckBattle3D()
    Actor player = Me()
    bool outdoors = TickOutdoors
    CheckLingering(player)
    TidyFleeCrowd()
    KeepWithdrawing()
    if Battle3DId == 0
        ClearDead3D(player)
        CheckCaptives(player)
        if outdoors
            int[] ids = DPLC:Plugin.BattleIds()
            int i = 0
            while i < ids.Length
                float[] s = DPLC:Plugin.BattleState(ids[i])
                ; s[6]: a night raid lying low until dark (seen 2026-11-13: ordered at night,
                ; the army arrived after dawn and went in by day)
                if ids[i] != Battle3DLeft && s.Length >= 7 && s[6] < 0.5 && KindIn3D(s[2] as int) && PlayerDist(s[0], s[1]) <= BATTLE3D_TAKE
                    StartBattle3D(ids[i], s, player)
                    return
                endif
                i += 1
            endwhile
        endif
        ; A column that arrived with no 3D battle to join: into the liberation fight if one
        ; is on, else it stays until it is out of sight.
        int h = 0
        while HandOver && h < HandOver.Length
            if OccupiedNode != "" && OccupierActors.Length > 0 && HandOver[h] && !HandOver[h].IsDead()
                if !OccupyAllies
                    OccupyAllies = new Actor[0]
                endif
                OccupyAllies.Add(HandOver[h])
            else
                Linger(HandOver[h])
            endif
            h += 1
        endwhile
        if OccupiedNode != "" && OccupyAllies && OccupyAllies.Length > 0
            StartFighting(OccupyAllies, OccupierActors)
        endif
        HandOver = new Actor[0]
        return
    endif
    float[] now3D = DPLC:Plugin.BattleState(Battle3DId)
    if now3D.Length < 6
        EndBattle3D()  ; settled meanwhile (a retreat order, the sim)
        return
    endif
    if RunPlan3D(player)
        return  ; the plan settled it (hit and run pulled out)
    endif
    ; Seen in game 2026-11-11 (encircle at the USS Riptide): men set down on the far
    ; side stood still, their enemy out of sight across the water. Every few ticks
    ; those not fighting walk in on the target (not while a plan holds them back).
    CloseInTicks += 1
    if CloseInTicks >= 3
        CloseInTicks = 0
        bool closing = Battle3DPlan == PLAN_ENCIRCLE || Battle3DPlan == PLAN_FRONTAL
        closing = closing || ((Battle3DPlan == PLAN_FLANK || Battle3DPlan == PLAN_BARRAGE) && Battle3DPhase >= 1)
        if closing && !Our3DBroken
            CloseIn(Our3D)
        endif
    endif
    ; Morale on both sides. Encircled, they cannot run (unless they saw it coming).
    bool trapped = Battle3DPlan == PLAN_ENCIRCLE && !Battle3DReady
    if !Enemy3DBroken && !trapped && GroupShouldBreak(Enemy3D, Battle3DFaction, Battle3DFaction == "gunners")
        Enemy3DBroken = true
        TakeCaptives(false, false)  ; those close by give up, the rest run
        bool orderly = Battle3DFaction == "gunners" && !GunnersRout()
        BreakGroup(Enemy3D, FLEE_ENEMY3D, Battle3DMarker, SideOfHome(Battle3DMarker, Battle3DFaction), orderly)
        if Battle3DFaction == "gunners" && !orderly
            Debug.Notification("The Gunners' line falls apart. They scatter!")
        else
            AnnounceBreak(Battle3DFaction, Battle3DFaction == "gunners" && Enemy3D[0] && Enemy3D[0].IsDead())
        endif
    endif
    if !Our3DBroken && Our3D.Length > 0 && DeadIn(Our3D) * 2 >= Our3D.Length && now3D[5] < ESCORT_BREAK_MORALE
        Our3DBroken = true
        BreakGroup(Our3D, FLEE_OURS3D, Battle3DMarker, Battle3DOurSide)
        Debug.Notification("Our men break and run!")
    endif
    float oursLost = 0.0
    float enemyLost = 0.0
    if Our3D.Length > 0
        oursLost = Battle3DOurs * (DeadIn(Our3D) as float / Our3D.Length as float)
    endif
    if Enemy3D.Length > 0
        enemyLost = Battle3DEnemy * (DeadIn(Enemy3D) as float / Enemy3D.Length as float)
    endif
    ShowLosses3D(oursLost, enemyLost)
    oursLost -= Battle3DOursShown  ; the result reports only what is not yet shown
    enemyLost -= Battle3DEnemyShown
    int theirs = StillFighting(Enemy3D, Battle3DMarker, Enemy3DBroken, FLEE_ENEMY3D)
    int ours = StillFighting(Our3D, Battle3DMarker, Our3DBroken, FLEE_OURS3D) + (Reserve3D.Length - DeadIn(Reserve3D))
    if theirs == 0
        TakeCaptives(true, true)  ; won: the living near it give up, the game's own too
        if Enemy3DBroken
            CountEscapees(Enemy3D, Battle3DMarker, Battle3DFaction)
        endif
        DPLC:Plugin.ResolveBattle3D(Battle3DId, oursLost, Battle3DEnemy, 1)
        EndBattle3D()
    elseif ours == 0
        int result = 2
        if Our3DBroken
            result = 3
        endif
        DPLC:Plugin.ResolveBattle3D(Battle3DId, oursLost, enemyLost, result)
        EndBattle3D()
    elseif player.GetDistance(Battle3DMarker) > BATTLE3D_LEAVE || !outdoors
        DPLC:Plugin.ResolveBattle3D(Battle3DId, oursLost, enemyLost, 0)  ; he left: the rounds go on
        Debug.Notification("You left battle #" + Battle3DId + ". The men fight on without you.")
        EndBattle3D()
    endif
EndFunction

; Seen 2026-11-13: our men died in the fight and the Battles page kept the same
; number until it ended. The dead now count each tick (what is already shown is not
; reported again with the result).
float Battle3DOursShown = 0.0
float Battle3DEnemyShown = 0.0

Function ShowLosses3D(float afOursLost, float afEnemyLost)
    float ours = afOursLost - Battle3DOursShown
    float theirs = afEnemyLost - Battle3DEnemyShown
    if ours < 0.01 && theirs < 0.01
        return
    endif
    if ours < 0.0
        ours = 0.0
    endif
    if theirs < 0.0
        theirs = 0.0
    endif
    if DPLC:Plugin.Battle3DLosses(Battle3DId, ours, theirs)
        Battle3DOursShown += ours
        Battle3DEnemyShown += theirs
    endif
EndFunction

; Gunners fall back in order (lore), but a crushing attack can still break them into a
; rout (2026-11-14): more likely the more of them have fallen than of ours, with their
; leader down, and when our plan caught them unready (flank, ambush, night raid,
; encircle).
bool Function GunnersRout()
    float theirs = 0.0
    float ours = 0.0
    if Enemy3D.Length > 0
        theirs = DeadIn(Enemy3D) as float / Enemy3D.Length as float
    endif
    if Our3D.Length > 0
        ours = DeadIn(Our3D) as float / Our3D.Length as float
    endif
    float chance = 0.1 + 0.8 * (theirs - ours)
    if Enemy3D.Length > 0 && Enemy3D[0] && Enemy3D[0].IsDead()
        chance += 0.2  ; the leader is down
    endif
    if !Battle3DReady && (Battle3DPlan == PLAN_FLANK || Battle3DPlan == PLAN_AMBUSH || Battle3DPlan == PLAN_NIGHT || Battle3DPlan == PLAN_ENCIRCLE)
        chance += 0.15
    endif
    if chance > 0.75
        chance = 0.75
    elseif chance < 0.05
        chance = 0.05
    endif
    return Utility.RandomFloat(0.0, 1.0) < chance
EndFunction

; Orders to a battle (the window, the holotape). Seen in game 2026-11-14: fighting in
; the battle himself, the player still had to wait for the radio, and reinforcements
; were refused. In the 3D fight they now take effect on the field at once.
string Function SendBattlePlan(int aiBattle, int aiPlan)
    if aiBattle <= 0 || !DPLC:Plugin.OrderPlan(aiBattle, aiPlan)
        return ""
    endif
    if aiBattle == Battle3DId
        Plan3DNow(aiPlan)
        return "New plan: " + DPLC:Plugin.PlanName(aiPlan) + ". The men change at once."
    endif
    return "New plan sent by radio: " + DPLC:Plugin.PlanName(aiPlan) + "."
EndFunction

string Function SendRetreat(int aiBattle)
    if aiBattle <= 0 || !DPLC:Plugin.OrderRetreat(aiBattle)
        return ""
    endif
    if aiBattle == Battle3DId
        Retreat3DNow()
        return "Retreat! The men fall back."
    endif
    return "Retreat ordered by radio."
EndFunction

string Function SendReinforcements(int aiBattle)
    float went = 0.0
    if aiBattle > 0
        went = DPLC:Plugin.ReinforceBattle(aiBattle, 5.0)
    endif
    if went <= 0.0
        return "No reinforcements: the reserve is empty, or this battle takes none."
    endif
    if aiBattle == Battle3DId
        Reinforce3DNow(went)
        return (went as int) + " more Minutemen join the fight."
    endif
    return (went as int) + " more Minutemen join the battle."
EndFunction

; The new plan from now on: the held-back group joins, the plan's timing starts again.
Function Plan3DNow(int aiPlan)
    Battle3DPlan = aiPlan
    if Battle3DPlan == PLAN_NIGHT && !IsNight()
        Battle3DPlan = PLAN_FRONTAL
    endif
    Battle3DPhase = 0
    Battle3DStartTime = Utility.GetCurrentRealTime()
    AddAll(Our3D, Reserve3D)
    Reserve3D = new Actor[0]
    if Battle3DPlan != PLAN_SIEGE && Battle3DPlan != PLAN_AMBUSH
        StartFighting(Our3D, Enemy3D)
    endif
    Debug.Notification("Battle #" + Battle3DId + ": new plan, " + DPLC:Plugin.PlanName(aiPlan) + ".")
EndFunction

; Our men fall back now; the simulation's rounds take over the retreat.
Function Retreat3DNow()
    if Battle3DId == 0
        return
    endif
    AddAll(Our3D, Reserve3D)
    Reserve3D = new Actor[0]
    float oursLost = 0.0
    float enemyLost = 0.0
    if Our3D.Length > 0
        oursLost = Battle3DOurs * (DeadIn(Our3D) as float / Our3D.Length as float)
    endif
    if Enemy3D.Length > 0
        enemyLost = Battle3DEnemy * (DeadIn(Enemy3D) as float / Enemy3D.Length as float)
    endif
    Withdraw(Our3D, Battle3DOurSide, RETREAT_DISTANCE)
    DPLC:Plugin.NoteDiagnostic("Battle #" + Battle3DId + " 3D: retreat, " + Withdrawing.Length + " men fall back (package: " + (FleeCrowd() != None) + ")")
    Debug.Notification("Battle #" + Battle3DId + ": our men fall back.")
    ; Seen in game 2026-11-14: right after the retreat the same battle was taken into
    ; 3D again (the player still there), with fresh men who did not run and the plan's
    ; opening line again. A battle we pulled out of is not taken again.
    Battle3DLeft = Battle3DId
    DPLC:Plugin.ResolveBattle3D(Battle3DId, oursLost - Battle3DOursShown, enemyLost - Battle3DEnemyShown, 0)
    EndBattle3D()
EndFunction

int Battle3DLeft = 0  ; the battle our men pulled out of (not taken into 3D again)

; Fresh men from the reserve come in from our side (as many as the fight may hold).
Function Reinforce3DNow(float afMen)
    int cap = DPLC:Plugin.Battle3DMax()
    if cap < 4
        cap = BATTLE3D_MAX
    endif
    int alive = StillFighting(Our3D, Battle3DMarker, Our3DBroken, FLEE_OURS3D)
    int n = Math.Ceiling(afMen)
    if alive + n > cap
        n = cap - alive
    endif
    Battle3DOurs += afMen
    if n > 0
        Actor[] fresh = SpawnOurs(n, Battle3DOurSide, 25.0, 1800.0, 2500.0)
        AddAll(Our3D, fresh)
        StartFighting(fresh, Enemy3D)
        Debug.Notification("Battle #" + Battle3DId + ": " + n + " more Minutemen come in.")
    endif
EndFunction

Function StartBattle3D(int aiBattle, float[] afState, Actor akPlayer)
    Battle3DMarker = SetMarker(Battle3DMarker)
    if !Battle3DMarker || !DPLC:Plugin.TakeBattle3D(aiBattle)
        return
    endif
    Battle3DOursShown = 0.0
    Battle3DEnemyShown = 0.0
    Battle3DMarker.SetPosition(afState[0], afState[1], TickZ)
    Battle3DMarker.MoveToNearestNavmeshLocation()
    Battle3DId = aiBattle
    Battle3DFaction = DPLC:Plugin.BattleFactionOf(aiBattle)
    Battle3DOurs = afState[3]
    Battle3DEnemy = afState[4]
    Our3DBroken = false
    Enemy3DBroken = false
    int cap = DPLC:Plugin.Battle3DMax()  ; balance.json battle3DMax (as big as the PC takes)
    if cap < 4
        cap = BATTLE3D_MAX
    endif
    int ourCount = Math.Ceiling(Battle3DOurs)
    int theirCount = Math.Ceiling(Battle3DEnemy)
    if ourCount > cap
        ourCount = cap
    endif
    ; Seen 2026-11-15 at Faneuil Hall: the game's own mutants there fought too, on top of
    ; the ones spawned for the battle. Those already there count: only the rest come.
    Faction home = Game.GetFormFromFile(FactionFormOf(Battle3DFaction), "Fallout4.esm") as Faction
    int already = 0
    if home
        Actor[] there = ActorsOf(DPLC:Plugin.SweepTargetsNear(afState[0], afState[1], 3000.0, home))
        int t = 0
        while t < there.Length
            if there[t] && !there[t].IsDead()
                already += 1
            endif
            t += 1
        endwhile
    endif
    theirCount -= already
    if theirCount > cap + 1
        theirCount = cap + 1
    elseif theirCount < 2
        theirCount = 2
    endif
    if already > 0
        DPLC:Plugin.NoteDiagnostic("Battle #" + aiBattle + " 3D: " + already + " of theirs already there, " + theirCount + " come")
    endif
    ; The plan, and whether this enemy has learned to meet it.
    float[] info = DPLC:Plugin.BattlePlanInfo(aiBattle)
    Battle3DPlan = PLAN_FRONTAL
    Battle3DReady = false
    if info.Length >= 5
        Battle3DPlan = info[0] as int
        Battle3DReady = info[2] > 0.5 || Utility.RandomFloat(0.0, 1.0) < info[4]
    endif
    if Battle3DPlan == PLAN_NIGHT && !IsNight()
        Battle3DPlan = PLAN_FRONTAL  ; no dark to hide in
    endif
    DPLC:Plugin.NoteDiagnostic("Battle #" + aiBattle + " 3D: plan " + DPLC:Plugin.PlanName(Battle3DPlan) + ", they were ready: " + Battle3DReady)
    Battle3DPhase = 0
    Battle3DStartTime = Utility.GetCurrentRealTime()
    Battle3DLastSally = Battle3DStartTime
    Reserve3D = new Actor[0]
    ClearFallBackGoals()
    float fromPlayer = HeadingOf(TickX - afState[0], TickY - afState[1])
    Battle3DOurSide = fromPlayer
    float flankSide = fromPlayer + 90.0
    if Utility.RandomInt(0, 1) == 1
        flankSide = fromPlayer - 90.0
    endif

    ; Theirs at the target; a ready enemy facing a flank keeps a guard on that side.
    if Battle3DPlan == PLAN_FLANK && Battle3DReady && theirCount >= 3
        int guard = theirCount / 3
        Enemy3D = SpawnGroup(Battle3DMarker, Battle3DFaction, theirCount - guard, 360.0, 300.0, 1200.0, None)
        Actor[] side = SpawnGroup(Battle3DMarker, Battle3DFaction, guard, flankSide, 1200.0, 1800.0, None, theirCount - guard)
        int g = 0
        while g < side.Length
            Enemy3D.Add(side[g])
            g += 1
        endwhile
    else
        Enemy3D = SpawnGroup(Battle3DMarker, Battle3DFaction, theirCount, 360.0, 300.0, 1200.0, None)
    endif

    ; Ours: the column the player saw marching in joins the main group first (no swap
    ; in front of him); the rest are placed by the plan.
    Our3D = new Actor[0]
    int k = 0
    while HandOver && k < HandOver.Length
        Actor walker = HandOver[k]
        if walker && !walker.IsDead() && Our3D.Length < ourCount
            Our3D.Add(walker)
        elseif walker
            Linger(walker)
        endif
        k += 1
    endwhile
    HandOver = new Actor[0]
    int held = 0
    if Battle3DPlan == PLAN_FLANK || Battle3DPlan == PLAN_FEINT
        held = ourCount / 2
    endif
    int front = ourCount - held - Our3D.Length
    if Battle3DPlan == PLAN_ENCIRCLE
        AddAll(Our3D, SpawnOurs(front, 0.0, 180.0, 1800.0, 2400.0))
    elseif Battle3DPlan == PLAN_SIEGE
        AddAll(Our3D, SpawnOurs(front, 0.0, 180.0, 3000.0, 3600.0))
    elseif Battle3DPlan == PLAN_AMBUSH
        AddAll(Our3D, SpawnOurs(front, fromPlayer, 40.0, 900.0, 1400.0))
    elseif Battle3DPlan == PLAN_NIGHT
        AddAll(Our3D, SpawnOurs(front, fromPlayer, 30.0, 1200.0, 1600.0))
    else
        AddAll(Our3D, SpawnOurs(front, fromPlayer, 25.0, 1800.0, 2500.0))
    endif
    if Battle3DPlan == PLAN_FLANK
        Reserve3D = SpawnOurs(held, flankSide, 20.0, 2200.0, 2800.0)
    elseif Battle3DPlan == PLAN_FEINT
        Reserve3D = SpawnOurs(held, fromPlayer, 20.0, 2800.0, 3300.0)
    endif

    ; Who opens fire.
    bool enemyAware = true
    bool oursAttack = true
    if Battle3DPlan == PLAN_AMBUSH
        enemyAware = Battle3DReady  ; read: they go for our hidden men at once
        oursAttack = Battle3DReady
    elseif Battle3DPlan == PLAN_NIGHT
        enemyAware = Battle3DReady  ; an alert camp
    elseif Battle3DPlan == PLAN_SIEGE
        enemyAware = false
        oursAttack = false
    elseif Battle3DPlan == PLAN_BARRAGE
        ; The guns first (the sim only keeps Barrage when guns are in range): our men
        ; wait while the shells fall, then go in (RunPlan3D).
        oursAttack = false
        Battle3DShells = 2 + (info[3] as int)
        if Battle3DShells > 6
            Battle3DShells = 6
        endif
    endif
    if oursAttack
        StartFighting(Our3D, Enemy3D)
    endif
    if enemyAware
        StartFighting(Enemy3D, Our3D)
    endif
    Debug.Notification("Battle #" + aiBattle + ": " + PlanOpening(Battle3DPlan, Battle3DReady, flankSide))
EndFunction

; One line when the player joins, by plan (system text).
string Function PlanOpening(int aiPlan, bool abReady, float afFlankSide)
    if aiPlan == PLAN_FLANK
        if abReady
            return "they guard their flank. The flank group goes in anyway."
        endif
        return "hold their eyes. The flank group comes in from the " + CompassWord(afFlankSide) + "."
    elseif aiPlan == PLAN_ENCIRCLE
        return "the ring is closed. None of them leaves."
    elseif aiPlan == PLAN_AMBUSH
        if abReady
            return "they saw the ambush. They come for our men!"
        endif
        return "our men lie in wait. Hold fire until they spring it."
    elseif aiPlan == PLAN_HITRUN
        return "strike hard. We pull out in a minute."
    elseif aiPlan == PLAN_FEINT
        return "the first line falls back soon. Draw them in."
    elseif aiPlan == PLAN_NIGHT
        if abReady
            return "their camp is awake. No surprise tonight."
        endif
        return "they have not seen us. First shot is ours."
    elseif aiPlan == PLAN_SIEGE
        return "our lines hold around them. Watch for a breakout."
    elseif aiPlan == PLAN_BARRAGE
        return "the guns fire first. Keep clear of the target!"
    endif
    return "you are here. Lead them!"
EndFunction

string Function CompassWord(float afHeading)
    string[] words = new string[8]
    words[0] = "north"
    words[1] = "north-east"
    words[2] = "east"
    words[3] = "south-east"
    words[4] = "south"
    words[5] = "south-west"
    words[6] = "west"
    words[7] = "north-west"
    float h = afHeading
    while h < 0.0
        h += 360.0
    endwhile
    while h >= 360.0
        h -= 360.0
    endwhile
    return words[(((h + 22.5) / 45.0) as int) % 8]
EndFunction

bool Function IsNight(float afHoursAhead = 0.0)
    float day = Utility.GetCurrentGameTime() + afHoursAhead / 24.0
    float hour = (day - Math.Floor(day)) * 24.0
    return hour >= 20.0 || hour < 6.0
EndFunction

; aiCount of our Minutemen around Battle3DMarker, within afSpread of afSide (180 = all
; round), afMin to afMax away. Not yet told to fight.
; Measured 2026-11-12: starting a 3D battle took 7.7 s, each man costing up to 17
; calls that wait a frame (4 tries of move, snap, read x, read y). Now the battle
; marker's position is read once, at most SPAWN_CAREFUL men (each with up to 3 tries)
; find their own spot, and the rest stand next to one of them (move, snap). Encircle
; keeps a careful spot for every man (they are spread all round), with 2 tries.
int SPAWN_CAREFUL = 3 Const

Actor[] Function SpawnOurs(int aiCount, float afSide, float afSpread, float afMin, float afMax)
    Actor[] out = new Actor[0]
    Actor[] anchors = new Actor[0]
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    float cx = Battle3DMarker.GetPositionX()
    float cy = Battle3DMarker.GetPositionY()
    bool allRound = afSpread >= 180.0
    int maxTries = 3
    if allRound
        maxTries = 2
    endif
    int k = 0
    while soldier && k < aiCount
        Actor man = Battle3DMarker.PlaceActorAtMe(soldier)
        if !man
            return out
        endif
        if !allRound && anchors.Length >= SPAWN_CAREFUL
            ; next to one of the men already standing well
            Actor beside = anchors[Utility.RandomInt(0, anchors.Length - 1)]
            man.MoveTo(beside, Utility.RandomFloat(-250.0, 250.0), Utility.RandomFloat(-250.0, 250.0), 0.0)
            man.MoveToNearestNavmeshLocation()
        else
            ; Seen in game 2026-11-11 (encircle at the USS Riptide, a wreck in the water):
            ; the nearest navmesh to a spot over water was either far off or on the
            ; enemy's deck. A spot that lands too close or too far is tried again
            ; elsewhere; the last try is on the player's side (he came over land).
            int tries = 0
            bool good = false
            while !good && tries < maxTries
                float angle = afSide + Utility.RandomFloat(-afSpread, afSpread)
                if allRound && tries == 0  ; evenly spaced (seen 2026-11-12 at Mass Bay with gaps)
                    angle = afSide + k * (360.0 / aiCount) + Utility.RandomFloat(-10.0, 10.0)
                endif
                if tries == maxTries - 1 && tries > 0
                    angle = Battle3DOurSide + Utility.RandomFloat(-25.0, 25.0)
                endif
                float dist = Utility.RandomFloat(afMin, afMax)
                man.MoveTo(Battle3DMarker, dist * Math.Sin(angle), dist * Math.Cos(angle), 0.0)
                man.MoveToNearestNavmeshLocation()
                float d = FlatDistance(man, cx, cy)
                good = d >= afMin * 0.6 && d <= afMax * 1.4
                tries += 1
            endwhile
            if good
                anchors.Add(man)
            elseif anchors.Length > 0
                man.MoveTo(anchors[0], Utility.RandomFloat(-250.0, 250.0), Utility.RandomFloat(-250.0, 250.0), 0.0)
                man.MoveToNearestNavmeshLocation()
            else
                man.MoveTo(Me(), Utility.RandomFloat(-300.0, 300.0), Utility.RandomFloat(-300.0, 300.0), 0.0)
                man.MoveToNearestNavmeshLocation()
            endif
        endif
        out.Add(man)
        k += 1
    endwhile
    return out
EndFunction

Function AddAll(Actor[] akInto, Actor[] akFrom)
    int k = 0
    while k < akFrom.Length
        akInto.Add(akFrom[k])
        k += 1
    endwhile
EndFunction

int CloseInTicks = 0

; Those of akGroup alive, out of combat and away from the target walk to it.
Function CloseIn(Actor[] akGroup)
    if !Battle3DMarker
        return
    endif
    Var[] args = new Var[2]
    args[0] = Battle3DMarker
    args[1] = 1.0
    int k = 0
    while k < akGroup.Length
        Actor a = akGroup[k]
        if a && !a.IsDead() && !a.IsInCombat() && a.GetDistance(Battle3DMarker) > 1000.0
            a.CallFunctionNoWait("PathToReference", args)
        endif
        k += 1
    endwhile
EndFunction

; ---------------------------------------------------------------- running off (2026-11-14)
; Seen in game 2026-11-14: men breaking or falling back took long to get away, ours
; and theirs. A walk order (PathToReference) loses to the game's combat AI: it pulls
; them back into the fight until the next tick gives the order again. With CK part Q
; the ref collection alias Fleeing (ID 22) holds them on a package that runs to their
; linked reference and ignores combat (its combat override list holds it there too);
; without it, the old walk orders. Either way they run faster (SpeedMult).
int FLEEING_ALIAS = 22 Const
float FLEE_SPEED = 135.0 Const

RefCollectionAlias CrowdCache
RefCollectionAlias Function FleeCrowd()
    if !CrowdCache
        CrowdCache = GetAlias(FLEEING_ALIAS) as RefCollectionAlias
    endif
    return CrowdCache
EndFunction

; Seen in game 2026-11-14 (a feint, a retreat): some men ran, some stayed. Each order
; to a man is several calls that wait a frame each; given to one man after another,
; and again to every man each tick, a tick took seconds and each walk was started over
; on every tick. Now each man's order runs in a thread of its own (all at once), and a
; man already running to the same goal is left alone (Runners, kept here).
Actor[] Runners
ObjectReference[] RunnerGoals

; Sends akWho running to akGoal, out of the fight; false without the package (CK part Q).
; abCowed: unaggressive and cowardly too (a rout, a feint), else nerve kept (a retreat).
bool Function RunOff(Actor akWho, ObjectReference akGoal, float afSpeed = 135.0, bool abCowed = false)
    if !akWho || !akGoal || !FleeCrowd()
        return false
    endif
    if !Runners
        Runners = new Actor[0]
        RunnerGoals = new ObjectReference[0]
    endif
    int i = Runners.Find(akWho)
    if i >= 0 && RunnerGoals[i] == akGoal
        return true  ; on its way already
    endif
    if i >= 0
        RunnerGoals[i] = akGoal
    elseif Runners.Length < 120
        Runners.Add(akWho)
        RunnerGoals.Add(akGoal)
    endif
    Var[] args = new Var[4]
    args[0] = akWho
    args[1] = akGoal
    args[2] = afSpeed
    args[3] = abCowed
    CallFunctionNoWait("RunOffNow", args)
    return true
EndFunction

Function RunOffNow(Actor akWho, ObjectReference akGoal, float afSpeed, bool abCowed)
    if !akWho || akWho.IsDead()
        return
    endif
    if abCowed
        akWho.SetValue(Game.GetAggressionAV(), 0.0)
        akWho.SetValue(Game.GetConfidenceAV(), 0.0)
    endif
    akWho.SetValue(SpeedMultAV(), afSpeed)
    akWho.SetLinkedRef(akGoal)
    RefCollectionAlias crowd = FleeCrowd()
    if crowd.Find(akWho) < 0
        crowd.AddRef(akWho)
    endif
    akWho.StopCombat()
    akWho.EvaluatePackage()
EndFunction

; Back to their own packages (a feint turning on the chasers, a new plan).
Function StopRunning(Actor akWho)
    if !akWho || !Runners
        return
    endif
    int i = Runners.Find(akWho)
    if i < 0
        return
    endif
    Runners.Remove(i)
    RunnerGoals.Remove(i)
    Var[] args = new Var[1]
    args[0] = akWho
    CallFunctionNoWait("StopRunningNow", args)
EndFunction

Function StopRunningNow(Actor akWho)
    if !akWho
        return
    endif
    RefCollectionAlias crowd = FleeCrowd()
    if crowd && crowd.Find(akWho) >= 0
        crowd.RemoveRef(akWho)
    endif
    if !akWho.IsDead()
        akWho.SetLinkedRef(None)
        akWho.SetValue(SpeedMultAV(), 100.0)
        akWho.EvaluatePackage()
    endif
EndFunction

; The dead, the deleted and those taken off leave the collection (every few ticks, in
; a thread of its own: a deleted actor stays while the alias holds it).
int TidyTicks = 0
Function TidyFleeCrowd()
    if Runners
        int k = Runners.Length
        while k > 0
            k -= 1
            if !Runners[k]
                Runners.Remove(k)
                RunnerGoals.Remove(k)
            endif
        endwhile
    endif
    TidyTicks += 1
    if TidyTicks >= 6 && FleeCrowd()
        TidyTicks = 0
        CallFunctionNoWait("TidyFleeCrowdNow", new Var[0])
    endif
EndFunction

Function TidyFleeCrowdNow()
    RefCollectionAlias crowd = FleeCrowd()
    int k = crowd.GetCount()
    while k > 0
        k -= 1
        Actor a = crowd.GetAt(k) as Actor
        if !a || a.IsDead() || a.IsDisabled()
            crowd.RemoveRef(crowd.GetAt(k))
            if a && Runners
                int i = Runners.Find(a)
                if i >= 0
                    Runners.Remove(i)
                    RunnerGoals.Remove(i)
                endif
            endif
        endif
    endwhile
EndFunction

ActorValue SpeedMultCache
ActorValue Function SpeedMultAV()
    if !SpeedMultCache
        SpeedMultCache = Game.GetFormFromFile(0x000002DA, "Fallout4.esm") as ActorValue  ; SpeedMult
    endif
    return SpeedMultCache
EndFunction

Function StartFighting(Actor[] akWho, Actor[] akAgainst)
    if akAgainst.Length == 0
        return
    endif
    ActorValue temper = Game.GetAggressionAV()
    int k = 0
    while k < akWho.Length
        Actor a = akWho[k]
        if a && !a.IsDead()
            StopRunning(a)
            if a.GetValue(temper) < 1.0
                a.SetValue(temper, 1.0)  ; back from a feigned or ordered fall-back
                if a.GetValue(Game.GetConfidenceAV()) < 1.0
                    a.SetValue(Game.GetConfidenceAV(), 3.0)  ; brave again
                endif
            endif
            Actor foe = akAgainst[k % akAgainst.Length]
            if foe && !foe.IsDead()
                a.StartCombat(foe)
            endif
        endif
        k += 1
    endwhile
EndFunction

; The plan's timed phases, each tick of the 3D battle. True if it settled the battle.
bool Function RunPlan3D(Actor akPlayer)
    float since = Utility.GetCurrentRealTime() - Battle3DStartTime
    if since < 0.0
        since = 1000.0
    endif
    ; Seen 2026-11-13 (Back Street Apparel): three raiders all died between two ticks
    ; (5 s), so the pull-out never came; the battle counted as won and our men went on
    ; killing the game's own raiders. A hit and run now pulls out even then.
    bool hitRunDone = Battle3DPlan == PLAN_HITRUN && Battle3DPhase == 0 && (since > HITRUN_TIME || DeadIn(Enemy3D) * 3 >= Enemy3D.Length)
    if !hitRunDone && Enemy3D.Length > 0 && AliveIn(Enemy3D) == 0
        return false  ; seen 2026-11-12: a feint fell back after the ghouls were all dead
    endif
    if Battle3DPlan == PLAN_BARRAGE && Battle3DPhase == 0
        ; A smoke round marks the target, then one shell a tick on their positions
        ; (real explosions: keep clear), then the assault.
        if Battle3DShells > 0
            Actor aim = None
            int k = Utility.RandomInt(0, Enemy3D.Length - 1)
            int tries = 0
            while !aim && tries < Enemy3D.Length
                if Enemy3D[k] && !Enemy3D[k].IsDead()
                    aim = Enemy3D[k]
                endif
                k = (k + 1) % Enemy3D.Length
                tries += 1
            endwhile
            Form shell = Game.GetFormFromFile(0x000AE812, "Fallout4.esm")  ; MinArtilleryExplosion
            if aim && shell
                if since < 6.0
                    Debug.Notification("Incoming! The guns open up.")
                endif
                DistantCursor = SetMarker(DistantCursor)
                if DistantCursor
                    DistantCursor.SetPosition(aim.GetPositionX() + Utility.RandomFloat(-250.0, 250.0), aim.GetPositionY() + Utility.RandomFloat(-250.0, 250.0), aim.GetPositionZ())
                    DistantCursor.PlaceAtMe(shell)
                endif
            endif
            Battle3DShells -= 1
        else
            Battle3DPhase = 1
            StartFighting(Our3D, Enemy3D)
            StartFighting(Enemy3D, Our3D)
            Debug.Notification("The guns fall silent. Go!")
        endif
    elseif Battle3DPlan == PLAN_FLANK && Battle3DPhase == 0 && since > FLANK_DELAY
        Battle3DPhase = 1
        StartFighting(Reserve3D, Enemy3D)
        AddAll(Our3D, Reserve3D)
        Reserve3D = new Actor[0]
        Debug.Notification("The flank group hits them!")
    elseif Battle3DPlan == PLAN_AMBUSH && Battle3DPhase == 0
        bool sprung = since > AMBUSH_SPRING || Battle3DReady
        int k = 0
        while !sprung && k < Enemy3D.Length
            sprung = Enemy3D[k] && (Enemy3D[k].IsInCombat() || Enemy3D[k].IsDead())
            k += 1
        endwhile
        if sprung
            Battle3DPhase = 1
            StartFighting(Our3D, Enemy3D)
            StartFighting(Enemy3D, Our3D)
            if !Battle3DReady
                Debug.Notification("The ambush springs!")
            endif
        endif
    elseif hitRunDone
        ; Seen in game 2026-11-08: Hit and Run fought to the last man. Now it pulls out.
        Battle3DPhase = 1
        float oursLost = Battle3DOurs * (DeadIn(Our3D) as float / Our3D.Length as float)
        float enemyLost = Battle3DEnemy * (DeadIn(Enemy3D) as float / Enemy3D.Length as float)
        FallBack(Our3D, Battle3DOurSide, 4500.0)
        int result = 0  ; the rounds finish it
        if enemyLost > oursLost
            result = 1  ; the raid did its job
        endif
        Debug.Notification("Hit and run: our men pull out.")
        DPLC:Plugin.ResolveBattle3D(Battle3DId, oursLost - Battle3DOursShown, enemyLost - Battle3DEnemyShown, result)
        EndBattle3D()
        return true
    elseif Battle3DPlan == PLAN_FEINT && Battle3DPhase == 0 && since > FEINT_BACK
        Battle3DPhase = 1
        ; Seen in game 2026-11-14: they ran a few steps and went back in. The fall-back
        ; point was 2600 out, about where they had started (1800-2500): it is now well
        ; behind the second line (2800-3300), so the chasers run into it.
        FallBack(Our3D, Battle3DOurSide, FEINT_RUN)
        DPLC:Plugin.NoteDiagnostic("Battle #" + Battle3DId + " 3D: feint falls back, " + Our3D.Length + " men, " + Reserve3D.Length + " held back, they were ready: " + Battle3DReady)
        if Battle3DReady
            StopFighting(Enemy3D)
            Debug.Notification("We fall back. They do not take the bait.")
        else
            Debug.Notification("We fall back. They give chase!")
        endif
    elseif Battle3DPlan == PLAN_FEINT && Battle3DPhase == 1
        KeepFallingBack(Our3D)
        bool turn = since > FEINT_BACK + FEINT_TURN
        if !turn && !Battle3DReady && Reserve3D.Length > 0 && Reserve3D[0]
            int k = 0
            while !turn && k < Enemy3D.Length
                turn = Enemy3D[k] && !Enemy3D[k].IsDead() && Enemy3D[k].GetDistance(Reserve3D[0]) < 1500.0
                k += 1
            endwhile
        endif
        if turn
            DPLC:Plugin.NoteDiagnostic("Battle #" + Battle3DId + " 3D: feint turns on them")
            Battle3DPhase = 2
            AddAll(Our3D, Reserve3D)
            Reserve3D = new Actor[0]
            StartFighting(Our3D, Enemy3D)
            StartFighting(Enemy3D, Our3D)
            Debug.Notification("Now! We turn on them!")
        endif
    elseif Battle3DPlan == PLAN_SIEGE && Utility.GetCurrentRealTime() - Battle3DLastSally > SIEGE_SALLY
        ; A breakout: a third of the living try our lines.
        Battle3DLastSally = Utility.GetCurrentRealTime()
        Actor[] sally = new Actor[0]
        int k = 0
        while k < Enemy3D.Length && sally.Length * 3 < Enemy3D.Length
            if Enemy3D[k] && !Enemy3D[k].IsDead() && !Enemy3D[k].IsInCombat()
                sally.Add(Enemy3D[k])
            endif
            k += 1
        endwhile
        if sally.Length > 0
            StartFighting(sally, Our3D)
            StartFighting(Our3D, sally)
            Debug.Notification("They try to break out!")
        endif
    endif
    return false
EndFunction

; An ordered fall-back (not a rout): they stop fighting and walk afDistance toward
; afSide. Their nerve holds; StartFighting sends them back in.
Function FallBack(Actor[] akGroup, float afSide, float afDistance)
    ObjectReference goal = SetMarker(None)
    if goal && Battle3DMarker
        goal.SetPosition(Battle3DMarker.GetPositionX() + afDistance * Math.Sin(afSide), Battle3DMarker.GetPositionY() + afDistance * Math.Cos(afSide), Battle3DMarker.GetPositionZ())
        goal.MoveToNearestNavmeshLocation()
    endif
    FallBackGoal = goal
    WalkBack(akGroup)
    if goal
        if !FallBackGoals
            FallBackGoals = new ObjectReference[0]
        endif
        FallBackGoals.Add(goal)
    endif
EndFunction

; Seen in game 2026-11-12: a feint went on fighting. Only unaggressive, the men were
; shot at, fought back and never walked. Now they are cowardly too (they run from
; fire instead of answering it) and the walk is given again every tick while the
; fall-back lasts (KeepFallingBack); StartFighting makes them brave again.
ObjectReference FallBackGoal
Function WalkBack(Actor[] akGroup)
    Var[] args = new Var[2]
    args[0] = FallBackGoal
    args[1] = 1.0
    int k = 0
    while k < akGroup.Length
        Actor a = akGroup[k]
        if a && !RunOff(a, FallBackGoal, FLEE_SPEED, true) && !a.IsDead()
            a.SetValue(Game.GetAggressionAV(), 0.0)
            a.SetValue(Game.GetConfidenceAV(), 0.0)
            a.StopCombat()
            if FallBackGoal
                a.CallFunctionNoWait("PathToReference", args)
            endif
        endif
        k += 1
    endwhile
EndFunction

; An ordered retreat (2026-11-14): unlike a rout or a feint they keep their nerve. Seen
; in game 2026-11-14: given as walk orders, the game's combat AI kept them fighting where
; they stood. Now they move back on the running-off package (combat cannot hold them)
; at a steady pace, well away (RETREAT_DISTANCE), and stay out of it there until they
; are out of the player's sight and taken off the map.
float WITHDRAW_MAX = 90.0 Const
float WITHDRAW_SPEED = 115.0 Const
int WITHDRAW_FIRE = 0 Const  ; every n-th tick let go to fire back; 0 never
float RETREAT_DISTANCE = 9000.0 Const  ; from the fight, toward our side (off the field)
Actor[] Withdrawing
Actor[] WithdrawDone  ; there or dead (from the threads), taken off the list each tick
ObjectReference WithdrawGoal
float WithdrawSince = 0.0
int WithdrawTicks = 0

Function Withdraw(Actor[] akGroup, float afSide, float afDistance)
    WithdrawGoal = SetMarker(WithdrawGoal)
    if !WithdrawGoal || !Battle3DMarker
        return
    endif
    WithdrawGoal.SetPosition(Battle3DMarker.GetPositionX() + afDistance * Math.Sin(afSide), Battle3DMarker.GetPositionY() + afDistance * Math.Cos(afSide), Battle3DMarker.GetPositionZ())
    WithdrawGoal.MoveToNearestNavmeshLocation()
    WithdrawSince = Utility.GetCurrentRealTime()
    WithdrawTicks = 0
    Withdrawing = new Actor[0]
    WithdrawDone = new Actor[0]
    Var[] args = new Var[2]
    args[0] = WithdrawGoal
    args[1] = 1.0
    int k = 0
    while k < akGroup.Length
        Actor a = akGroup[k]
        if a
            if !RunOff(a, WithdrawGoal, WITHDRAW_SPEED, false)
                a.CallFunctionNoWait("PathToReference", args)  ; without CK part Q
            endif
            Withdrawing.Add(a)
        endif
        k += 1
    endwhile
EndFunction

Function KeepWithdrawing()
    if !Withdrawing || Withdrawing.Length == 0
        return
    endif
    int k = Withdrawing.Length
    if !WithdrawGoal || Utility.GetCurrentRealTime() - WithdrawSince > WITHDRAW_MAX
        Withdrawing = new Actor[0]  ; those still short of it run on (the package holds them)
        return
    endif
    while k > 0
        k -= 1
        if !Withdrawing[k] || (WithdrawDone && WithdrawDone.Find(Withdrawing[k]) >= 0)
            Withdrawing.Remove(k)
        endif
    endwhile
    WithdrawDone = new Actor[0]
    WithdrawTicks += 1
    ; Seen in game 2026-11-14: let go every third tick to fire back, they ran back into
    ; the fight and then off again. They now keep going until they are there.
    bool fire = WITHDRAW_FIRE > 0 && WithdrawTicks % WITHDRAW_FIRE == 0
    k = 0
    while k < Withdrawing.Length
        Var[] args = new Var[2]  ; one each: the thread reads it later
        args[0] = Withdrawing[k]
        args[1] = fire
        CallFunctionNoWait("WithdrawStep", args)
        k += 1
    endwhile
EndFunction

; One man of an ordered retreat, each tick (a thread of its own).
Function WithdrawStep(Actor akWho, bool abFire)
    ; Seen in game 2026-11-14: let go at the fall-back point, they went back into the
    ; fight and back again. They stay on the running package there (it holds them at the
    ; point, out of the fight) until they are out of sight and taken off (Linger).
    if !akWho || akWho.IsDead() || akWho.IsDisabled() || akWho.GetDistance(WithdrawGoal) < 500.0
        if WithdrawDone
            WithdrawDone.Add(akWho)
        endif
        return
    endif
    if abFire
        StopRunning(akWho)  ; turn and fire for a tick
    elseif !RunOff(akWho, WithdrawGoal, WITHDRAW_SPEED, false)
        Var[] args = new Var[2]
        args[0] = WithdrawGoal
        args[1] = 1.0
        akWho.CallFunctionNoWait("PathToReference", args)
    endif
EndFunction

; Those of akGroup not yet on their way to the fall-back point are sent (seen
; 2026-11-14: some stopped short). With the package, a man already running there is
; left alone; without it, the walk is given again to those fighting or short of it.
Function KeepFallingBack(Actor[] akGroup)
    Actor[] caught = new Actor[0]
    bool onPackage = FleeCrowd() != None
    int k = 0
    while k < akGroup.Length
        Actor a = akGroup[k]
        if a
            if onPackage
                caught.Add(a)  ; RunOff skips those on their way
            elseif !a.IsDead() && (a.IsInCombat() || (FallBackGoal && a.GetDistance(FallBackGoal) > 500.0))
                caught.Add(a)
            endif
        endif
        k += 1
    endwhile
    if caught.Length > 0
        WalkBack(caught)
    endif
EndFunction

Function StopFighting(Actor[] akGroup)
    int k = 0
    while k < akGroup.Length
        if akGroup[k] && !akGroup[k].IsDead()
            akGroup[k].StopCombat()
        endif
        k += 1
    endwhile
EndFunction

ObjectReference[] FallBackGoals  ; markers placed by FallBack, deleted at the next battle or load

Function ClearFallBackGoals()
    int k = 0
    while FallBackGoals && k < FallBackGoals.Length
        if FallBackGoals[k]
            FallBackGoals[k].Delete()
        endif
        k += 1
    endwhile
    FallBackGoals = new ObjectReference[0]
EndFunction

; The fight is over (or handed back): the dead stay until he leaves; the living stay
; too and go once he cannot see them (seen in game 2026-11-08: they vanished in front
; of him). abNow (a load): the living go at once.
Function EndBattle3D(bool abNow = false)
    int k = 0
    while Reserve3D && k < Reserve3D.Length
        KeepOrDelete(Reserve3D[k], abNow)
        k += 1
    endwhile
    Reserve3D = new Actor[0]
    k = 0
    while k < Our3D.Length
        KeepOrDelete(Our3D[k], abNow)
        k += 1
    endwhile
    k = 0
    while k < Enemy3D.Length
        KeepOrDelete(Enemy3D[k], abNow)
        k += 1
    endwhile
    Our3D = new Actor[0]
    Enemy3D = new Actor[0]
    Battle3DId = 0
EndFunction

Function KeepOrDelete(Actor akWho, bool abNow = false)
    if !akWho
        return
    endif
    if akWho.IsDead()
        if !Dead3D
            Dead3D = new Actor[0]
        endif
        Dead3D.Add(akWho)
    elseif abNow
        akWho.Disable()
        akWho.Delete()
    else
        Linger(akWho)
    endif
EndFunction

; Spawned actors whose part is over: they stop fighting and stay where they are; each
; goes (deleted, no save bloat) once the player is LINGER_FAR away, or cannot see it
; after LINGER_SEEN real seconds, or after LINGER_MAX in any case.
float LINGER_FAR = 4000.0 Const
float LINGER_SEEN = 30.0 Const
float LINGER_MAX = 300.0 Const
Actor[] Lingering
float[] LingerSince

Function Linger(Actor akWho)
    if !akWho
        return
    endif
    if !Lingering
        Lingering = new Actor[0]
        LingerSince = new float[0]
    endif
    if akWho.IsDead()
        KeepOrDelete(akWho)
        return
    endif
    if Lingering.Length >= 120  ; never grows without end
        akWho.Disable()
        akWho.Delete()
        return
    endif
    akWho.StopCombat()  ; no EvaluatePackage: it would cancel a fall-back walk
    Lingering.Add(akWho)
    LingerSince.Add(Utility.GetCurrentRealTime())
EndFunction

; Measured 2026-11-12: after a battle, up to dozens of men lingered and each was
; asked its distance, line of sight and death every tick (three frame waits each).
; Now LINGER_PER_TICK of them per tick, taking turns from the end of the list.
int LINGER_PER_TICK = 4 Const
int LingerCursor = -1

Function CheckLingering(Actor akPlayer)
    if !Lingering || Lingering.Length == 0
        return
    endif
    float now = Utility.GetCurrentRealTime()
    if LingerCursor < 0 || LingerCursor >= Lingering.Length
        LingerCursor = Lingering.Length - 1
    endif
    int k = LingerCursor
    int checked = 0
    while k >= 0 && checked < LINGER_PER_TICK
        checked += 1
        Actor a = Lingering[k]
        float since = now - LingerSince[k]
        bool go = !a || since < 0.0 || since > LINGER_MAX || akPlayer.GetDistance(a) > LINGER_FAR
        if !go && since > LINGER_SEEN && !akPlayer.HasDetectionLOS(a)
            go = true
        endif
        if a && a.IsDead()
            ; Seen 2026-11-13 (USS Riptide): our men killed by the game's own Gunners after
            ; the fight was won left the garrison's number as it was.
            Faction mm = Game.GetFormFromFile(MINUTEMEN_FACTION, "Fallout4.esm") as Faction
            if mm && a.IsInFaction(mm)
                DPLC:Plugin.MenKilled(a.GetPositionX(), a.GetPositionY(), 1.0)
            endif
            KeepOrDelete(a)
            go = true
        elseif go && a
            StopRunning(a)  ; the alias would keep it
            a.Disable()
            a.Delete()
        endif
        if go
            Lingering.Remove(k)
            LingerSince.Remove(k)
        endif
        k -= 1
    endwhile
    LingerCursor = k  ; -1: the next tick starts again from the end
EndFunction

Function ClearDead3D(Actor akPlayer)
    if !Dead3D || Dead3D.Length == 0 || (Battle3DMarker && akPlayer.GetDistance(Battle3DMarker) < BATTLE3D_LEAVE)
        return
    endif
    int k = 0
    while k < Dead3D.Length
        if Dead3D[k]
            Dead3D[k].Delete()
        endif
        k += 1
    endwhile
    Dead3D = new Actor[0]
EndFunction

; ---------------------------------------------------------------- morale in 3D
; Smarter enemies in 3D: attackers come from out of sight on
; their sector's side and are told to attack; Gunners come in a squad with a leader
; (LvlGunnerBoss), a marksman and riflemen, and the leader radios a second wave once
; half the first is down. A group breaks when half of it is dead, or (Gunners) its
; leader is: the living lose their nerve and run (Confidence 0). Gunners fall back in
; order, raiders and the Forged scatter; super mutants and creatures fight to the end.
; Whoever gets away (FLED_DISTANCE from the fight) regroups in their sector in the
; simulation (EnemyFled). Our convoy guards break too when half are down and the
; escort's morale is low.
float FLED_DISTANCE = 3000.0 Const
float ESCORT_BREAK_MORALE = 40.0 Const

bool Function FactionBreaks(string asFaction)
    return asFaction == "gunners" || asFaction == "raiders" || asFaction == "forged"
EndFunction

int Function AliveIn(Actor[] akGroup)  ; alive and not taken off, one DLL call
    if !akGroup || akGroup.Length == 0
        return 0
    endif
    return DPLC:Plugin.GroupAlive(akGroup)
EndFunction

; ---------------------------------------------------------------- captives (2026-11-12)
; Raiders kneeling in fear were shot by our men, even
; after they stopped fighting. Now Gunners, raiders and the Forged give up instead:
; when their group breaks, those near the fight; when we win, all still alive near
; it, the game's own (vanilla) ones too, so nobody is left to hunt down. They stop,
; leave their factions, stand still, and our men stop shooting. The simulation sends
; them to work at the held sector nearby (sites grow faster); the held camp shows
; some of them at work. Once the player is away they are led off: ours deleted, the
; game's own disabled.
float CAPTIVE_RANGE = 5000.0 Const  ; the whole of a sector like Mass Bay (radius 5000)
Actor[] CaptivesOurs     ; spawned by the mod
Actor[] CaptivesVanilla  ; the game's own
bool CaptivesReady = false
Faction CaptivesFaction  ; the game's faction that the game's own captives leave
ObjectReference CaptivesAt

bool Function TakesCaptives(string asFaction)
    return asFaction == "gunners" || asFaction == "raiders" || asFaction == "forged"
EndFunction

; Seen 2026-11-12: the game crashed at Mass Bay right after 14 of the game's own
; Gunners were found to give up (as before with sweeps that killed the game's own
; ghouls). The game's own now give up one per tick in CheckCaptives (they leave only
; the battle's faction, not all of them, and stand restrained), then are taken away
; (disabled) once out of the player's sight; each step is written to DPLC.log first,
; so a crash names the actor.
bool Function GiveUp(Actor akWho, bool abOurs)
    if !akWho || akWho.IsDead()
        return false
    endif
    if abOurs
        akWho.StopCombat()
        akWho.RemoveFromAllFactions()
        akWho.SetValue(Game.GetAggressionAV(), 0.0)
        akWho.SetValue(Game.GetConfidenceAV(), 0.0)
        akWho.SetRestrained(true)
        CaptivesOurs.Add(akWho)
    else
        CaptivesVanilla.Add(akWho)  ; calmed and taken away in CheckCaptives
    endif
    return true
EndFunction

; Those of Enemy3D near the fight (abAll: anywhere near) give up; with abVanilla, the
; game's own of that faction around it too. Returns how many.
int Function TakeCaptives(bool abAll, bool abVanilla)
    if !TakesCaptives(Battle3DFaction) || !Battle3DMarker
        return 0
    endif
    if !CaptivesReady  ; an empty array tests false, so a flag
        CaptivesOurs = new Actor[0]
        CaptivesVanilla = new Actor[0]
        CaptivesReady = true
    endif
    float reach = 1500.0
    if abAll
        reach = CAPTIVE_RANGE + 2000.0
    endif
    int taken = 0
    int k = 0
    while k < Enemy3D.Length
        Actor a = Enemy3D[k]
        if a && !a.IsDead() && a.GetDistance(Battle3DMarker) < reach && GiveUp(a, true)
            Enemy3D[k] = None  ; not deleted with the battle, not counted as fighting
            taken += 1
        endif
        k += 1
    endwhile
    if abVanilla
        Faction who = Game.GetFormFromFile(FactionFormOf(Battle3DFaction), "Fallout4.esm") as Faction
        CaptivesFaction = who
        if who
            Actor[] vanilla = ActorsOf(DPLC:Plugin.SweepTargetsNear(Battle3DMarker.GetPositionX(), Battle3DMarker.GetPositionY(), CAPTIVE_RANGE, who))
            DPLC:Plugin.NoteDiagnostic("Captives found: " + vanilla.Length)  ; the list reached Papyrus
            k = 0
            while k < vanilla.Length
                ; the list now holds the whole faction around it: skip those already calmed
                if vanilla[k] && vanilla[k].GetValue(Game.GetAggressionAV()) > 0.0 && CaptivesVanilla.Find(vanilla[k]) < 0 && GiveUp(vanilla[k], false)
                    taken += 1
                endif
                k += 1
            endwhile
        endif
    endif
    if taken > 0
        k = 0
        while k < Our3D.Length  ; stop shooting them
            if Our3D[k] && !Our3D[k].IsDead()
                Our3D[k].StopCombat()
            endif
            k += 1
        endwhile
        CaptivesAt = Battle3DMarker
        int zone = DPLC:Plugin.AddCaptives(Battle3DMarker.GetPositionX(), Battle3DMarker.GetPositionY(), taken as float)
        if zone >= 0
            Debug.Notification(taken + " of them give up. They will work at " + DPLC:Plugin.ZoneName(zone) + ".")
        else
            Debug.Notification(taken + " of them give up.")
        endif
    endif
    return taken
EndFunction

; Led off once the player is away.
Function CheckCaptives(Actor akPlayer)
    if !CaptivesReady || (CaptivesOurs.Length == 0 && CaptivesVanilla.Length == 0)
        return
    endif
    ; The game's own: one per tick, calmed, then taken away once out of sight.
    int v = 0
    bool stepped = false
    while !stepped && v < CaptivesVanilla.Length
        Actor a = CaptivesVanilla[v]
        if a && !a.IsDisabled() && !a.IsDead()
            stepped = true
            if a.GetValue(Game.GetAggressionAV()) > 0.0  ; not yet given up
                DPLC:Plugin.NoteDiagnostic("Captive calm: " + a.GetFormID())
                a.SetValue(Game.GetAggressionAV(), 0.0)
                a.SetValue(Game.GetConfidenceAV(), 0.0)
                if CaptivesFaction
                    a.RemoveFromFaction(CaptivesFaction)  ; only the battle's faction
                endif
                a.StopCombat()
                a.SetRestrained(true)
                StopFighting(Our3D)
            elseif !akPlayer.HasDetectionLOS(a) || akPlayer.GetDistance(a) > PLACE_SHOW
                DPLC:Plugin.NoteDiagnostic("Captive away: " + a.GetFormID())
                a.Disable()
            else
                stepped = false  ; still in sight: the next one
            endif
        endif
        v += 1
    endwhile
    if CaptivesAt && akPlayer.GetDistance(CaptivesAt) < PLACE_HIDE
        return
    endif
    int k = 0
    while k < CaptivesOurs.Length
        if CaptivesOurs[k]
            CaptivesOurs[k].Disable()
            CaptivesOurs[k].Delete()
        endif
        k += 1
    endwhile
    k = 0
    while k < CaptivesVanilla.Length
        if CaptivesVanilla[k] && !CaptivesVanilla[k].IsDead()
            CaptivesVanilla[k].Disable()  ; the game's own: taken away for good
        endif
        k += 1
    endwhile
    CaptivesOurs = new Actor[0]
    CaptivesVanilla = new Actor[0]
EndFunction

; One DLL call for the whole group (asking each actor waits a frame per actor).
int Function DeadIn(Actor[] akGroup)
    if !akGroup || akGroup.Length == 0
        return 0
    endif
    return DPLC:Plugin.GroupDead(akGroup)
EndFunction

; Half of them dead, or (Gunners, abLeader) the leader: index 0.
bool Function GroupShouldBreak(Actor[] akGroup, string asFaction, bool abLeader)
    if !FactionBreaks(asFaction) || akGroup.Length == 0
        return false
    endif
    if abLeader && akGroup[0] && akGroup[0].IsDead()
        return true
    endif
    return DeadIn(akGroup) * 2 >= akGroup.Length
EndFunction

; Seen in game 2026-11-06: a broken Forged stayed stuck (cornered cowards cower in
; place), so the fight never ended. Now the broken stop fighting and walk off toward
; a point on their side (afSide); one that has not got away after FLEE_GIVE_UP real
; seconds slips away once the player cannot see it, after FLEE_FORCE in any case.
float FLEE_GIVE_UP = 20.0 Const  ; 45 until 2026-11-14 (seen in play: they took too long to get away)
float FLEE_FORCE = 60.0 Const    ; 120 until 2026-11-14
int FLEE_SOS = 0 Const
int FLEE_ESCORT = 1 Const
int FLEE_DEFENSE = 2 Const
int FLEE_OCCUPIERS = 3 Const
int FLEE_ENEMY3D = 4 Const
int FLEE_OURS3D = 5 Const
ObjectReference[] FleeGoals
float[] FleeSince

; Seen in game 2026-11-13 (Jamaica Plain): broken Gunners knelt and cowered (nerve 0),
; and the Gunners never surrender (lore). abOrderly: they keep their nerve and only stop
; attacking while they walk off; if cornered or shot at they fight back.
Function BreakGroup(Actor[] akGroup, int aiSlot, ObjectReference akCenter, float afSide, bool abOrderly = false)
    if !FleeGoals || FleeGoals.Length < 6
        FleeGoals = new ObjectReference[6]
        FleeSince = new float[6]
    endif
    FleeSince[aiSlot] = Utility.GetCurrentRealTime()
    if !FleeOrderly || FleeOrderly.Length < 6
        FleeOrderly = new bool[6]
    endif
    FleeOrderly[aiSlot] = abOrderly
    ObjectReference goal = None
    if akCenter
        goal = SetMarker(FleeGoals[aiSlot])
        FleeGoals[aiSlot] = goal
    endif
    if goal
        float dist = FLED_DISTANCE + 1500.0
        goal.SetPosition(akCenter.GetPositionX() + dist * Math.Sin(afSide), akCenter.GetPositionY() + dist * Math.Cos(afSide), akCenter.GetPositionZ())
        goal.MoveToNearestNavmeshLocation()
    endif
    ActorValue nerve = Game.GetConfidenceAV()
    ActorValue temper = Game.GetAggressionAV()
    Var[] args = new Var[2]
    args[0] = goal
    args[1] = 1.0
    int k = 0
    while k < akGroup.Length
        Actor a = akGroup[k]
        if a && !a.IsDead()
            if abOrderly
                ; Cautious (0 would cower), still hostile: they fall back shooting and stay
                ; red on the compass (unaggressive ones showed as if friendly, 2026-11-13).
                a.SetValue(nerve, 1.0)
                if goal
                    a.CallFunctionNoWait("PathToReference", args)
                endif
            else
                a.SetValue(nerve, 0.0)
                a.SetValue(temper, 0.0)
            endif
            if abOrderly
                ; walking off already, fighting as they go (a little faster)
                a.SetValue(SpeedMultAV(), FLEE_SPEED)
            elseif RunOff(a, goal)
                ; the package runs them off, out of the fight (CK part Q)
            elseif goal
                a.StopCombat()
                a.CallFunctionNoWait("PathToReference", args)
            else
                a.EvaluatePackage()
            endif
        endif
        k += 1
    endwhile
EndFunction

bool[] FleeOrderly  ; by slot: the group falls back in order (Gunners)
float CORNERED = 1500.0 Const  ; an orderly one closer than this to the player stands and fights

; Seen in game 2026-11-13: one shot Gunner brought the whole retreating group back into
; the fight (the game's allies help each other), and those who could get away turned
; to fight instead of fighting their way out. Each tick an orderly one drawn into a
; fight walks on, unless the player is on him.
Function KeepRetreating(Actor akWho, int aiSlot, Actor akPlayer)
    if !FleeOrderly || aiSlot < 0 || aiSlot >= FleeOrderly.Length || !FleeOrderly[aiSlot] || !FleeGoals[aiSlot]
        return
    endif
    ; Not cornered: keep him moving off (he keeps his weapon up and may shoot as he goes).
    if akWho.GetDistance(akPlayer) > CORNERED
        Var[] args = new Var[2]
        args[0] = FleeGoals[aiSlot]
        args[1] = 1.0
        akWho.CallFunctionNoWait("PathToReference", args)
    endif
EndFunction

; Real seconds since the group in aiSlot broke (FLEE_FORCE if unknown, e.g. a load).
float Function BrokenFor(int aiSlot)
    if aiSlot < 0 || !FleeSince || aiSlot >= FleeSince.Length
        return FLEE_FORCE
    endif
    float since = Utility.GetCurrentRealTime() - FleeSince[aiSlot]
    if since < 0.0
        return FLEE_FORCE
    endif
    return since
EndFunction

; Alive and still in it: not broken, or broken but not yet away. A broken one stuck
; too long is taken off (disabled; it counts as got away).
int Function StillFighting(Actor[] akGroup, ObjectReference akCenter, bool abBroken, int aiSlot = -1)
    float since = 0.0
    if abBroken
        since = BrokenFor(aiSlot)
    endif
    Actor player = Me()
    int n = 0
    int k = 0
    while k < akGroup.Length
        Actor a = akGroup[k]
        if a && !a.IsDead() && !a.IsDisabled() && (!abBroken || a.GetDistance(akCenter) < FLED_DISTANCE)
            if abBroken && since >= FLEE_GIVE_UP && !player.HasDetectionLOS(a)
                a.Disable(true)
                DPLC:Plugin.NoteDiagnostic("A broken fighter stuck " + (since as int) + " s was taken off")
            elseif abBroken && since >= FLEE_FORCE
                ; Seen 2026-11-15 at Hangman's Alley: cornered in the alley they stood still,
                ; then vanished in front of the player. Cornered in view: they give up.
                if !CaptivesReady
                    CaptivesOurs = new Actor[0]
                    CaptivesVanilla = new Actor[0]
                    CaptivesReady = true
                endif
                if GiveUp(a, true)
                    akGroup[k] = None
                    CaptivesAt = akCenter
                    DPLC:Plugin.NoteDiagnostic("A broken fighter cornered " + (since as int) + " s gave up")
                endif
            elseif abBroken && since < FLEE_GIVE_UP
                KeepRetreating(a, aiSlot, player)
                n += 1
            elseif abBroken && since >= FLEE_GIVE_UP && !a.IsInCombat()
                ; Seen 2026-11-13: cowering in view, they kept the fight going forever (the
                ; player left, came back, and it started again). Beaten: not fighting.
            else
                n += 1
            endif
        endif
        k += 1
    endwhile
    return n
EndFunction

; Broken ones that got away regroup in their sector (the simulation).
Function CountEscapees(Actor[] akGroup, ObjectReference akCenter, string asFaction)
    int away = 0
    int k = 0
    while k < akGroup.Length
        if akGroup[k] && !akGroup[k].IsDead()
            away += 1
        endif
        k += 1
    endwhile
    if away > 0 && akCenter
        DPLC:Plugin.EnemyFled(asFaction, akCenter.GetPositionX(), akCenter.GetPositionY(), away)
    endif
EndFunction

Function AnnounceBreak(string asFaction, bool abLeaderDown)
    if asFaction == "gunners"
        if abLeaderDown
            Debug.Notification("Their leader is down. The Gunners fall back!")
        else
            Debug.Notification("The Gunners fall back in order!")
        endif
    else
        Debug.Notification("The " + asFaction + " break and run!")
    endif
EndFunction

; Heading (degrees) from akCenter toward the faction's nearest sector; random if none.
float Function SideOfHome(ObjectReference akCenter, string asFaction)
    float[] home = DPLC:Plugin.FactionHome(asFaction, akCenter.GetPositionX(), akCenter.GetPositionY())
    if home.Length < 2
        return Utility.RandomFloat(0.0, 360.0)
    endif
    return HeadingOf(home[0] - akCenter.GetPositionX(), home[1] - akCenter.GetPositionY())
EndFunction

; A Gunner squad: the leader first, then a marksman, the rest riflemen and shotguns.
ActorBase Function GunnerRole(int aiIndex)
    int id = 0x000DE964  ; LvlGunnerSemiAuto
    if aiIndex == 0
        id = 0x00075345  ; LvlGunnerBoss
    elseif aiIndex == 1
        id = 0x0007050B  ; LvlGunnerSniper
    elseif aiIndex % 3 == 0
        id = 0x0015BDD1  ; LvlGunnerShotgun
    endif
    ActorBase base = Game.GetFormFromFile(id, "Fallout4.esm") as ActorBase
    if !base
        base = LvlGunner
    endif
    return base
EndFunction

; Spawns aiCount of a faction out of sight around akCenter, within 40 degrees of
; afSide (360 = all round), between afMin and afMax away, told to attack akTarget.
; abSquad: Gunner roles from aiFirstIndex (0 = with the leader).
Actor[] Function SpawnGroup(ObjectReference akCenter, string asFaction, int aiCount, float afSide, float afMin, float afMax, Actor akTarget, int aiFirstIndex = 0)
    Actor[] squad = new Actor[0]
    ActorBase base = EnemyBase(asFaction)
    int k = 0
    while k < aiCount
        ActorBase who = base
        if asFaction == "gunners"
            who = GunnerRole(aiFirstIndex + k)
        endif
        Actor a = akCenter.PlaceActorAtMe(who)
        if a
            float angle = Utility.RandomFloat(0.0, 360.0)
            if afSide < 360.0
                angle = afSide + Utility.RandomFloat(-40.0, 40.0)
            endif
            float dist = Utility.RandomFloat(afMin, afMax)
            ; Heading: 0 north (+y), clockwise; MoveTo offsets are x, y.
            a.MoveTo(akCenter, dist * Math.Sin(angle), dist * Math.Cos(angle), 0.0)
            a.MoveToNearestNavmeshLocation()
            if akTarget
                a.StartCombat(akTarget)
            endif
            squad.Add(a)
        endif
        k += 1
    endwhile
    return squad
EndFunction

; The leveled enemy of a faction: the quest's properties for the three armies, the
; creatures and the Forged straight from Fallout4.esm (no CK change).
ActorBase Function EnemyBase(string asFaction)
    int id = 0
    if asFaction == "gunners"
        return LvlGunner
    elseif asFaction == "supermutants"
        return LvlSuperMutant
    elseif asFaction == "ghouls"
        id = 0x0022B62D  ; LvlFeralGhoulNoLegendary
    elseif asFaction == "mirelurks"
        id = 0x0019DDD9  ; LvlMirelurkAll
    elseif asFaction == "deathclaws"
        id = 0x00239FB0  ; LvlDeathclaw_LevelGated
    elseif asFaction == "forged"
        id = 0x0002A664  ; LvlForgedAggro
    elseif asFaction == "cultists"
        id = 0x0002FB88  ; LvlChildrenofAtom
    elseif asFaction == "synths"
        id = 0x0007533A  ; LvlSynth
    endif
    ActorBase base = None
    if id != 0
        base = Game.GetFormFromFile(id, "Fallout4.esm") as ActorBase
    endif
    if !base
        base = LvlRaider
    endif
    return base
EndFunction

Function SpawnFight()
    SpawnedAttackers = new Actor[0]
    SpawnedConvoy = new Actor[0]
    ; The player is near, so the navmesh is loaded: stand the spot on walkable ground.
    SOSMarker.MoveToNearestNavmeshLocation()

    if ActiveSOSMarch
        ; An army on the march: its Minutemen (up to six of them in 3D), no Brahmin.
        ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
        int men = Math.Ceiling(DPLC:Plugin.ConvoyTroops(ActiveSOS))
        if men > 6
            men = 6
        elseif men < 2
            men = 2
        endif
        int m = 0
        while soldier && m < men
            SpawnedConvoy.Add(SOSMarker.PlaceActorAtMe(soldier))
            m += 1
        endwhile
    else
        SpawnedConvoy.Add(SOSMarker.PlaceActorAtMe(LvlBrahmin))
        SpawnedConvoy.Add(SOSMarker.PlaceActorAtMe(LvlConvoyGuard))
        SpawnedConvoy.Add(SOSMarker.PlaceActorAtMe(LvlConvoyGuard))
    endif

    int n = Utility.RandomInt(AttackersMin, AttackersMax)
    if ActiveSOSFaction == "deathclaws"
        n = 1  ; one is plenty
    elseif ActiveSOSFaction == "ghouls"
        n += 3  ; a swarm
    endif
    SOSBroken = false
    SOSEscortBroken = false
    SOSWaveCalled = false
    SOSWave2 = 0
    Actor guard = SpawnedConvoy[1]
    if ActiveSOSFaction == "gunners" && n >= 4
        SOSWave2 = n / 3  ; held back: the leader radios for them
        n -= SOSWave2
    endif
    ; Armies come from their sector's side, out of sight; creatures from all round.
    float side = 360.0
    if FactionBreaks(ActiveSOSFaction) || ActiveSOSFaction == "supermutants"
        side = SideOfHome(SOSMarker, ActiveSOSFaction)
    endif
    SpawnedAttackers = SpawnGroup(SOSMarker, ActiveSOSFaction, n, side, 1800.0, 2800.0, guard)
    if ActiveSOSGlowing && SpawnedAttackers.Length > 0
        ; One of them is a Glowing One: it takes the first one's place.
        ActorBase glow = Game.GetFormFromFile(0x000B7ED3, "Fallout4.esm") as ActorBase  ; LvlFeralGhoulGlowingOneAggro1024
        Actor first = SpawnedAttackers[0]
        if glow && first
            Actor one = first.PlaceActorAtMe(glow)
            if one
                one.StartCombat(guard)
                first.Delete()
                SpawnedAttackers[0] = one
            endif
        endif
    endif
EndFunction

; The convoy fight's morale: their second wave, their break, our escort's break.
bool SOSBroken = false
bool SOSEscortBroken = false
bool SOSWaveCalled = false
int SOSWave2 = 0

Function UpdateSOSMorale()
    if !SOSBroken && !SOSWaveCalled && SOSWave2 > 0 && SpawnedAttackers.Length > 0 && SpawnedAttackers[0] && !SpawnedAttackers[0].IsDead() && DeadIn(SpawnedAttackers) * 2 >= SpawnedAttackers.Length
        SOSWaveCalled = true
        Actor[] more = SpawnGroup(SOSMarker, ActiveSOSFaction, SOSWave2, SideOfHome(SOSMarker, ActiveSOSFaction), 2500.0, 3200.0, Me(), SpawnedAttackers.Length)
        int k = 0
        while k < more.Length
            SpawnedAttackers.Add(more[k])
            k += 1
        endwhile
        Debug.Notification("The Gunner leader radios for help. More are coming!")
    endif
    if !SOSBroken && (SOSWaveCalled || SOSWave2 == 0) && GroupShouldBreak(SpawnedAttackers, ActiveSOSFaction, ActiveSOSFaction == "gunners")
        SOSBroken = true
        BreakGroup(SpawnedAttackers, FLEE_SOS, SOSMarker, SideOfHome(SOSMarker, ActiveSOSFaction), ActiveSOSFaction == "gunners")
        AnnounceBreak(ActiveSOSFaction, SpawnedAttackers[0] && SpawnedAttackers[0].IsDead())
    elseif !SOSBroken && ActiveSOSFaction == "gunners" && SpawnedAttackers.Length > 0 && SpawnedAttackers[0] && SpawnedAttackers[0].IsDead()
        SOSBroken = true  ; the leader fell before calling the second wave
        SOSWave2 = 0
        BreakGroup(SpawnedAttackers, FLEE_SOS, SOSMarker, SideOfHome(SOSMarker, ActiveSOSFaction), ActiveSOSFaction == "gunners")
        AnnounceBreak(ActiveSOSFaction, true)
    endif
    ; Our escort: half the guards down and their morale low, the rest run.
    if !SOSEscortBroken
        Actor[] guards = new Actor[0]
        int g = 0
        while g < SpawnedConvoy.Length
            if SpawnedConvoy[g] && SpawnedConvoy[g].GetActorBase() != LvlBrahmin
                guards.Add(SpawnedConvoy[g])
            endif
            g += 1
        endwhile
        float morale = DPLC:Plugin.ConvoyMorale(ActiveSOS)
        if guards.Length > 0 && DeadIn(guards) * 2 >= guards.Length && morale >= 0.0 && morale < ESCORT_BREAK_MORALE
            SOSEscortBroken = true
            BreakGroup(guards, FLEE_ESCORT, SOSMarker, SideOfHome(SOSMarker, ActiveSOSFaction) + 180.0)
            Debug.Notification("Our escort breaks and runs!")
        endif
    endif
EndFunction

Function ClearSOS(bool abWon)
    SetObjectiveDisplayed(SOS_OBJECTIVE, false)
    SOSAlias.Clear()
    ActiveSOS = 0
    ActiveSOSFaction = ""
    ActiveSOSEngaged = false
    CleanupSpawns()
EndFunction

Function CleanupSpawns()
    ; Dead or alive, spawned actors are released so they never bloat the save.
    int k = 0
    while k < SpawnedAttackers.Length
        if SpawnedAttackers[k]
            SpawnedAttackers[k].Delete()
        endif
        k += 1
    endwhile
    k = 0
    while k < SpawnedConvoy.Length
        if SpawnedConvoy[k]
            SpawnedConvoy[k].Delete()
        endif
        k += 1
    endwhile
    SpawnedAttackers = new Actor[0]
    SpawnedConvoy = new Actor[0]
EndFunction

; ---------------------------------------------------------------- escort settlers
; Settlers escorting a convoy are away from their settlement (disabled) until it
; arrives or turns back; in a raid most of them die. Parallel arrays, one entry per
; settler on the road.
Actor[] EscortActors
int[] EscortConvoys
string[] EscortHomes
float SETTLER_ESCAPE_CHANCE = 0.3 Const

Function SendSettlers(int aiConvoy, string asHome, Actor[] akSettlers)
    if !EscortActors
        EscortActors = new Actor[0]
        EscortConvoys = new int[0]
        EscortHomes = new string[0]
    endif
    int i = 0
    while i < akSettlers.Length && EscortActors.Length < 120
        Actor a = akSettlers[i]
        if a && !a.IsDead()
            a.Disable()
            EscortActors.Add(a)
            EscortConvoys.Add(aiConvoy)
            EscortHomes.Add(asHome)
        endif
        i += 1
    endwhile
EndFunction

Function ReturnSettlers(int aiConvoy, bool abRaided)
    if !EscortActors
        return
    endif
    int i = EscortConvoys.Length - 1
    while i >= 0
        if EscortConvoys[i] == aiConvoy
            Actor a = EscortActors[i]
            ObjectReference home = NodeRef(EscortHomes[i])
            if a
                a.Enable()
                if home
                    a.MoveTo(home)
                endif
                if abRaided && Utility.RandomFloat() >= SETTLER_ESCAPE_CHANCE
                    a.Kill()
                endif
            endif
            EscortActors.Remove(i)
            EscortConvoys.Remove(i)
            EscortHomes.Remove(i)
        endif
        i -= 1
    endwhile
EndFunction

; ---------------------------------------------------------------- war layer
; Leaving a lair the player cleared himself (the game marks it cleared) makes its
; sector no man's land: nobody holds it. An assault order takes it without a fight;
; left alone, the game respawns the old owner there (CheckVacantLairs). Finding a lair
; we hold respawned (no longer cleared) is the enemy's counterattack.
Event Actor.OnLocationChange(Actor akSender, Location akOldLoc, Location akNewLoc)
    if akOldLoc && akOldLoc.IsCleared()
        string lair = LairAtLocation(akOldLoc)
        if lair != "" && DPLC:Plugin.LairEmptied(lair)
            Debug.Notification(DPLC:Plugin.NodeName(lair) + " is cleared: no man's land. Send men to hold it.")
        elseif lair == ""
            int zone = ZoneAtLocation(akOldLoc)
            if zone >= 0 && DPLC:Plugin.ZoneEmptied(zone)
                Debug.Notification(DPLC:Plugin.ZoneName(zone) + " is cleared: no man's land. Send men to hold it.")
            endif
        endif
    endif
    if akNewLoc && !akNewLoc.IsCleared()
        string lair = LairAtLocation(akNewLoc)
        if lair != "" && DPLC:Plugin.LairHeld(lair)
            ; Our garrison keeps it clear (the respawned
            ; generic enemies are swept); an empty lair is retaken (ZoneAttacked event).
            if DPLC:Plugin.LairFoundRespawned(lair) == 1
                Debug.Notification("Our garrison at " + DPLC:Plugin.NodeName(lair) + " cleared out stragglers.")
            endif
        endif
    endif
EndEvent

; No man's land the game respawned: the old owner is back (once a minute). Lairs and
; sectors with a Location ask the game's cleared flag; area sectors are seen in
; CheckAreaClear.
; Seen 2026-11-13: Saugus Ironworks was cleared in the game's own quest, yet the Forged
; still held it in the simulation: a place counts only when the player leaves it
; cleared, and he had done that before. Once a minute the lairs, and a few sectors in
; turn, whose Location the game marks cleared become no man's land.
int ClearedScanAt = 0
int CLEARED_SCAN_PER_MINUTE = 8 Const

Function CatchUpCleared()
    int count = DPLC:Plugin.LairCount()
    int i = 0
    while i < count
        string lair = DPLC:Plugin.LairAt(i)
        if !DPLC:Plugin.LairHeld(lair)
            Location loc = NodeLocation(lair)
            if loc && loc.IsCleared() && DPLC:Plugin.LairEmptied(lair)
                Debug.Notification(DPLC:Plugin.NodeName(lair) + " was cleared: no man's land. Send men to hold it.")
            endif
        endif
        i += 1
    endwhile
    int zones = DPLC:Plugin.ZoneCount()
    int done = 0
    while zones > 0 && done < CLEARED_SCAN_PER_MINUTE
        if ClearedScanAt >= zones
            ClearedScanAt = 0
        endif
        int z = ClearedScanAt
        ClearedScanAt += 1
        done += 1
        if DPLC:Plugin.ZoneClearMethod(z) == 1 && !DPLC:Plugin.ZoneVacant(z)
            Location loc = ZoneLocation(z)
            if loc && loc.IsCleared() && DPLC:Plugin.ZoneEmptied(z)
                Debug.Notification(DPLC:Plugin.ZoneName(z) + " was cleared: no man's land. Send men to hold it.")
            endif
        endif
    endwhile
EndFunction

Function CheckVacantLairs()
    CatchUpCleared()
    string[] lairs = DPLC:Plugin.VacantLairs()
    int i = 0
    while i < lairs.Length
        Location loc = NodeLocation(lairs[i])
        if loc && !loc.IsCleared() && DPLC:Plugin.VacantRetaken(lairs[i])
            Debug.Notification("The enemy is back at " + DPLC:Plugin.NodeName(lairs[i]) + ".")
        endif
        i += 1
    endwhile
    int[] zones = DPLC:Plugin.VacantZones()
    i = 0
    while i < zones.Length
        if DPLC:Plugin.ZoneClearMethod(zones[i]) == 1
            Location loc = ZoneLocation(zones[i])
            if loc && !loc.IsCleared() && DPLC:Plugin.ZoneRetaken(zones[i])
                Debug.Notification("The enemy is back at " + DPLC:Plugin.ZoneName(zones[i]) + ".")
            endif
        endif
        i += 1
    endwhile
EndFunction

; The sector (with no lair node) whose own Location this is, -1 if none.
int Function ZoneAtLocation(Location akLoc)
    int count = DPLC:Plugin.ZoneCount()
    int i = 0
    while i < count
        if DPLC:Plugin.ZoneClearMethod(i) == 1 && ZoneLocation(i) == akLoc
            return i
        endif
        i += 1
    endwhile
    return -1
EndFunction

; Big places the game never marks cleared ("clear": "area"): the player near the
; centre, enemies of the sector's faction seen there, then none of them left among
; the loaded actors (captives do not count) = no man's land. Once the player has been
; away, finding at least two of them there again = the game respawned them.
int AreaZone = -1
bool AreaSeen = false
bool[] VacantAway

Function CheckAreaClear(Actor akPlayer)
    if !VacantAway || VacantAway.Length < 128
        VacantAway = new bool[128]
    endif
    float px = TickX
    float py = TickY
    ; Retaken: vacant area sectors.
    int[] zones = DPLC:Plugin.VacantZones()
    int i = 0
    while i < zones.Length
        int z = zones[i]
        if z < 128 && DPLC:Plugin.ZoneClearMethod(z) == 2
            float[] area = DPLC:Plugin.ZoneArea(z)
            if area.Length >= 3
                float d = Math.Sqrt((px - area[0]) * (px - area[0]) + (py - area[1]) * (py - area[1]))
                if d > area[2] + 1500.0
                    VacantAway[z] = true
                elseif VacantAway[z] && d <= AreaReach(area[2]) && HostilesAround(z, area) >= 2 && DPLC:Plugin.ZoneRetaken(z)
                    VacantAway[z] = false
                    Debug.Notification("The enemy is back at " + DPLC:Plugin.ZoneName(z) + ".")
                endif
            endif
        endif
        i += 1
    endwhile
    ; Cleared: the sector the player stands in.
    if AreaZone < 0
        AreaZone = DPLC:Plugin.AreaZoneNear(px, py)
        AreaSeen = false
        if AreaZone < 0
            return
        endif
    endif
    float[] here = DPLC:Plugin.ZoneArea(AreaZone)
    if here.Length < 3 || DPLC:Plugin.ZoneVacant(AreaZone) || DPLC:Plugin.ZoneClearMethod(AreaZone) != 2
        AreaZone = -1
        return
    endif
    float dist = Math.Sqrt((px - here[0]) * (px - here[0]) + (py - here[1]) * (py - here[1]))
    if dist > AreaReach(here[2]) + 500.0
        AreaZone = -1  ; he left before it was cleared
        return
    endif
    int left = HostilesAround(AreaZone, here)
    if left > 0
        AreaSeen = true
    elseif AreaSeen && DPLC:Plugin.ZoneEmptied(AreaZone)
        if AreaZone < 128
            VacantAway[AreaZone] = false
        endif
        Debug.Notification(DPLC:Plugin.ZoneName(AreaZone) + " is cleared: no man's land. Send men to hold it.")
        AreaZone = -1
    endif
EndFunction

float Function AreaReach(float afRadius)
    float reach = afRadius * 0.5
    if reach > 3000.0
        reach = 3000.0
    endif
    return reach
EndFunction

; Living enemies of the sector's faction around its centre, captives left out (they
; were calmed: aggression 0).
int Function HostilesAround(int aiZone, float[] afArea)
    Faction who = Game.GetFormFromFile(FactionFormOf(DPLC:Plugin.ZoneFaction(aiZone)), "Fallout4.esm") as Faction
    if !who
        return 0
    endif
    return DPLC:Plugin.SweepTargetsNear(afArea[0], afArea[1], afArea[2], who).Length  ; living, captives left out
EndFunction

; Form ids from the DLL as actors. Seen 2026-11-13 (Back Street Apparel): the game
; crashed while the DLL handed a list of actors to Papyrus; it now hands form ids.
Actor[] Function ActorsOf(int[] aiIds)
    Actor[] out = new Actor[0]
    int k = 0
    while k < aiIds.Length
        Actor a = Game.GetForm(aiIds[k]) as Actor
        if a
            out.Add(a)
        endif
        k += 1
    endwhile
    return out
EndFunction

; Seen in game 2026-11-12: Faction.IsPlayerEnemy said False for raiders, Gunners,
; super mutants, the Forged and synths alike, and every sector vanished. That check
; is gone; synths follow the Institute's standing in the simulation instead.

; War layer 2 events. System text; the writer may
; replace it later.
Function OnWar2Event(int i, int aiType)
    string note = DPLC:Plugin.EventNote(i)
    if aiType == EVENT_SOLDIER_PROMOTED
        Debug.Notification("Promoted: " + note + ".")
    elseif aiType == EVENT_SOLDIER_FELL
        Debug.Notification(note + " has fallen.")
    elseif aiType == EVENT_SPY_REPORT
        Debug.Notification(note)
    elseif aiType == EVENT_SPY_CAUGHT
        Debug.Notification("Our agent " + note + " was caught.")
    elseif aiType == EVENT_ENEMY_SPY_CAUGHT
        Debug.Notification(note)
    elseif aiType == EVENT_DAILY_REPORT
        if !Me().IsInCombat()
            Debug.MessageBox(DPLC:Plugin.DailyReportText())
        endif
    elseif aiType == EVENT_FRONT_ORDER
        Debug.Notification(note)
    elseif aiType == EVENT_ENEMY_RELIEF
        Debug.Notification(note)
        if DPLC:Plugin.EventFlag(i) && DPLC:Plugin.EventBattle(i) == Battle3DId && Battle3DId > 0
            SpawnRelief3D(DPLC:Plugin.EventZone(i), DPLC:Plugin.EventOurs(i))
        endif
    elseif aiType == EVENT_FEINT_REVEALED
        Debug.Notification(note)
    elseif aiType == EVENT_SITE_GREW || aiType == EVENT_SITE_LOST
        if DPLC:Plugin.EventFlag(i) || aiType == EVENT_SITE_LOST  ; ours, or a place changing hands
            SiteNotes += 1
            if SiteNotes <= 2  ; many places can grow in one tick: two notices, then a count
                Debug.Notification(note)
            elseif SiteNotes == 3
                Debug.Notification("Other places change too. See the morning report.")
            endif
        endif
    endif
EndFunction

; A relief army reaches the battle the player fights in 3D: it comes in from the side
; of the sector that sent it, out of sight, and joins the enemy group.
Function SpawnRelief3D(int aiFromZone, float afMen)
    if !Battle3DMarker || Enemy3DBroken
        return
    endif
    int count = Math.Ceiling(afMen)
    int cap = DPLC:Plugin.Battle3DMax() / 2
    if cap < 2
        cap = 2
    endif
    if count > cap
        count = cap
    endif
    float side = Utility.RandomFloat(0.0, 360.0)
    float[] from = DPLC:Plugin.ZonePosition(aiFromZone)
    if from.Length >= 2
        side = HeadingOf(from[0] - Battle3DMarker.GetPositionX(), from[1] - Battle3DMarker.GetPositionY())
    endif
    Actor[] relief = SpawnGroup(Battle3DMarker, Battle3DFaction, count, side, 2500.0, 3200.0, Me(), Enemy3D.Length)
    AddAll(Enemy3D, relief)
    Battle3DEnemy += afMen
    Debug.Notification("Enemy reinforcements coming in!")
EndFunction

Function OnWarEvent(int i, int aiType)
    int zone = DPLC:Plugin.EventZone(i)
    string name = DPLC:Plugin.ZoneName(zone)
    string scouts = DPLC:Plugin.EventNote(i)
    if scouts != "" && aiType == EVENT_ZONE_ATTACKED
        Debug.Notification(scouts)  ; the enemy's plan, seen coming
    endif
    if aiType == EVENT_ZONE_TAKEN
        float[] salvage = DPLC:Plugin.LastSalvage()
        if salvage.Length >= 4 && (salvage[3] as int) == zone && (salvage[0] >= 1.0 || salvage[2] >= 1.0)
            Debug.Notification("Salvage: " + (salvage[0] as int) + " weapons, " + (salvage[1] as int) + " supplies, " + (salvage[2] as int) + " freed captives join.")
        endif
    endif
    if aiType == EVENT_ZONE_TAKEN
        string enemy = DPLC:Plugin.EventFaction(i)
        if scouts == "occupied"
            ; no man's land walked into: the march notice says so
        elseif DPLC:Plugin.EventFlag(i)
            Debug.Notification(name + " taken. The " + enemy + " are routed!")
        elseif enemy == "gunners"
            Debug.Notification(name + " taken. The gunners fall back in order.")
        else
            Debug.Notification(name + " taken. The " + enemy + " scatter.")
        endif
    elseif aiType == EVENT_ZONE_ATTACKED
        OnZoneAttacked(i, zone, name)
    elseif aiType == EVENT_ZONE_HELD
        Debug.Notification(name + " held. The attack was beaten off.")
    elseif aiType == EVENT_ZONE_LOST
        if DPLC:Plugin.EventFlag(i)
            Debug.Notification("We left " + name + ". The garrison is safe.")
        else
            Debug.Notification(name + " has fallen.")
        endif
    elseif aiType == EVENT_CHECKPOINT_LOST
        if DPLC:Plugin.EventFlag(i)
            Debug.Notification("Checkpoint at " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " taken by the " + DPLC:Plugin.EventFaction(i) + ".")
        else
            Debug.Notification("Checkpoint at " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " overrun.")
        endif
    else
        OnBattleEvent(i, aiType, name)
    endif
EndFunction

; Enemy posts, ours taken or blown up, feints (system lines until the writer's).
Function OnPostEvent(int i, int aiType)
    string place = DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i))
    string enemy = DPLC:Plugin.EventFaction(i)
    if aiType == EVENT_ENEMY_POST_BUILT
        if DPLC:Plugin.EventFlag(i)
            Debug.Notification("The " + enemy + " pushed a post forward to " + place + ".")
        else
            Debug.Notification("The " + enemy + " set up a post at " + place + ".")
        endif
    elseif aiType == EVENT_ENEMY_POST_GONE
        if DPLC:Plugin.EventFlag(i)
            Debug.Notification("The " + enemy + " post at " + place + " is destroyed.")
        else
            Debug.Notification("The " + enemy + " left their post at " + place + ".")
        endif
    elseif aiType == EVENT_CHECKPOINT_CAPTURED
        Debug.Notification("The post at " + place + " is ours. " + (DPLC:Plugin.EventBattleNumbers(i)[0] as int) + " men hold it.")
    elseif aiType == EVENT_CHECKPOINT_SCUTTLED
        Debug.Notification("Our post at " + place + " is blown up. The men fall back.")
    elseif aiType == EVENT_DIVERSION_DRAWN
        string sector = DPLC:Plugin.ZoneName(DPLC:Plugin.EventZone(i))
        Debug.Notification("Feint at " + sector + ": the " + enemy + " pull men from elsewhere for " + (DPLC:Plugin.EventHoldHours(i) as int) + " h.")
    endif
EndFunction

; ---------------------------------------------------------------- field reports
; Battles are fought in rounds by the simulation. The radio reports the start, every
; third round, the moment morale breaks, and the end; the holotape shows the rest
; (DPLC:Terminal.ShowBattles). Placeholder texts until the writer's.
int ReportEveryRounds = 3

; ---------------------------------------------------------------- raids (2026-11-13)
; A won raid says what it carried home and how long the sector stays weak. If the
; sector is emptied (no man's land) within RAID_OFFER_DAYS of a raid there, C.H.A.S.E.
; offers to send the raid's men to hold it (the order confirm box; no fight).
int BATTLE_RAID = 2 Const
float RAID_OFFER_DAYS = 0.25 Const  ; 6 game hours
int LastRaidZone = -1
float LastRaidDay = 0.0
float LastRaidMen = 0.0

Function RaidEnded(int i, bool abWon)
    int zone = DPLC:Plugin.EventZone(i)
    if abWon
        string note = DPLC:Plugin.EventNote(i)
        if note != ""
            Debug.Notification(note)
        endif
        float[] loot = DPLC:Plugin.LastSalvage()
        if loot.Length >= 4 && (loot[3] as int) == zone && (loot[0] >= 1.0 || loot[1] >= 1.0)
            Debug.Notification("Raid loot: " + (loot[0] as int) + " weapons, " + (loot[1] as int) + " supplies.")
        endif
    endif
    float[] n = DPLC:Plugin.EventBattleNumbers(i)
    LastRaidZone = zone
    LastRaidDay = Utility.GetCurrentGameTime()
    LastRaidMen = 0.0
    if n.Length >= 1
        LastRaidMen = n[0]
    endif
EndFunction

Function CheckRaidWipeOut()
    if LastRaidZone < 0
        return
    endif
    if Utility.GetCurrentGameTime() - LastRaidDay > RAID_OFFER_DAYS
        LastRaidZone = -1
        return
    endif
    if !DPLC:Plugin.ZoneVacant(LastRaidZone)
        return
    endif
    int zone = LastRaidZone
    LastRaidZone = -1  ; asked once
    float men = LastRaidMen
    if men > DPLC:Plugin.Manpower()
        men = DPLC:Plugin.Manpower()
    endif
    men = Math.Floor(men)
    if men < 1.0 || !DPLC_OrderConfirmMenu
        return
    endif
    Location loc = ZoneLocation(zone)
    LocationAlias where = GetAlias(ORDER_LOCATION_ALIAS) as LocationAlias
    if where && loc
        where.ForceLocationTo(loc)
        DPLC:Plugin.SetAliasText(self, ORDER_LOCATION_ALIAS, loc)
    endif
    Debug.Notification(DPLC:Plugin.ZoneName(zone) + " is empty after the raid. Hold it?")
    if DPLC_OrderConfirmMenu.Show(men, 100.0) != 0
        return  ; Cancel
    endif
    int id = DPLC:Plugin.StartMarch(ORDER_ASSAULT, DPLC:Plugin.ZoneId(zone), men, 0.0, PLAN_FRONTAL)
    if id == -999999
        Debug.MessageBox(DPLC:Plugin.ZoneName(zone) + ": " + (men as int) + " Minutemen take it without a fight.")
    elseif id > 0
        Debug.MessageBox(DPLC:Plugin.ZoneName(zone) + ": army #" + id + " (" + (men as int) + " Minutemen) marches to hold it.\nArrives in about " + (Math.Ceiling(DPLC:Plugin.MarchHoursLeft(id)) as int) + " h.")
    endif
EndFunction

Function OnBattleEvent(int i, int aiType, string asSector)
    int battle = DPLC:Plugin.EventBattle(i)
    float[] n = DPLC:Plugin.EventBattleNumbers(i)
    int kind = DPLC:Plugin.EventBattleKind(i)
    if kind == BATTLE_SETTLEMENT_DEFENSE || kind == BATTLE_LIBERATION || kind == BATTLE_UPRISING || kind == BATTLE_POST_ASSAULT
        asSector = DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i))
    endif
    if aiType == EVENT_BATTLE_STARTED
        Debug.Notification("Battle #" + battle + " begins at " + asSector + ".")
    elseif aiType == EVENT_BATTLE_REPORT && n.Length >= 3
        int r = DPLC:Plugin.EventRound(i)
        string note = DPLC:Plugin.EventNote(i)
        if DPLC:Plugin.EventOutcome(i) == 0 && (r == 1 || r % ReportEveryRounds == 0 || n[2] < 40.0)
            if note != ""
                Debug.Notification("#" + battle + " hour " + r + ": " + note)
            endif
            Debug.Notification("#" + battle + ": " + (n[0] as int) + " of ours, about " + (n[1] as int) + " of theirs. Morale " + (n[2] as int) + ".")
        endif
    elseif aiType == EVENT_BATTLE_ENDED
        int outcome = DPLC:Plugin.EventOutcome(i)
        string result = "won"
        if outcome == 2
            result = "lost"
        elseif outcome == 3
            result = "lost: our men broke and ran"
        elseif outcome == 4
            result = "over: we fell back in order"
        endif
        Debug.Notification("Battle #" + battle + " at " + asSector + " " + result + ".")
        if kind == BATTLE_RAID
            RaidEnded(i, outcome == 1)
        endif
    elseif aiType == EVENT_COMMANDER_WOUNDED
        Debug.Notification("Our field commander is wounded and will be out for a few days.")
    endif
EndFunction

; Defend (the garrison and checkpoints fight at the deadline) or withdraw now.
Function OnZoneAttacked(int i, int aiZone, string asName)
    if !DPLC:Plugin.ZoneUnderAttack(aiZone)
        return  ; already settled while the event waited: its own event reports it
    endif
    float hours = DPLC:Plugin.EventHoldHours(i)
    if !DPLC_ZoneAttackMenu
        Debug.Notification("Counterattack on " + asName + " in " + (hours as int) + " h.")
        return
    endif
    LocationAlias sector = GetAlias(WAR_SECTOR_ALIAS) as LocationAlias
    Location loc = NodeLocation(DPLC:Plugin.ZoneLair(aiZone))
    if sector && loc
        sector.ForceLocationTo(loc)
    endif
    DPLC:Plugin.SetAliasText(self, WAR_SECTOR_ALIAS, loc)
    if DPLC_ZoneAttackMenu.Show(DPLC:Plugin.EventWinChance(i) * 100.0, hours) == 1
        DPLC:Plugin.WithdrawZone(aiZone)  ; ZoneLost (withdrawn) follows
    endif
EndFunction

; ---------------------------------------------------------------- settlements
; A settlement that falls is occupied in our system only.
; The workshop keeps its owner and its settlers; it gives no recruits, sends and takes
; no convoys and feeds no one until an assault (holotape) or the player frees it.
; Placeholder texts until the writer's.

Function OnSettlementEvent(int i, int aiType)
    string node = DPLC:Plugin.EventNodeId(i)
    string name = DPLC:Plugin.NodeName(node)
    string enemy = DPLC:Plugin.EventFaction(i)
    if aiType == EVENT_SETTLEMENT_ATTACKED
        OnSettlementAttacked(i, node, name)
    elseif aiType == EVENT_SETTLEMENT_HELD
        Debug.Notification(name + " held. The " + enemy + " were beaten off.")
        if node == DefendNode
            SetObjectiveCompleted(DEFEND_OBJECTIVE)
            EndDefense()
        endif
    elseif aiType == EVENT_SETTLEMENT_OCCUPIED
        if DPLC:Plugin.EventFlag(i)
            Debug.Notification("We left " + name + " to the " + enemy + ". The garrison is safe.")
        else
            Debug.Notification(name + " has fallen to the " + enemy + ".")
        endif
        if node == DefendNode
            SetObjectiveFailed(DEFEND_OBJECTIVE)
            EndDefense()
        endif
        RefreshOccupied()
    elseif aiType == EVENT_SETTLEMENT_LIBERATED
        Debug.Notification(name + " is free again.")
        RefreshOccupied()
    elseif aiType == EVENT_SETTLEMENT_UPRISING
        ; A battle in rounds; its Liberate marker is already on the map. Getting there
        ; while it lasts brings the occupiers out and the settlers fight beside you.
        Debug.Notification("Uprising at " + name + "! The settlers fight the " + enemy + ".")
        SetObjectiveDisplayed(LIBERATE_OBJECTIVE, true, true)
    elseif aiType == EVENT_UPRISING_CRUSHED
        Debug.Notification("Uprising at " + name + " crushed by the " + enemy + ".")
        Reprisal(node, name)
    endif
EndFunction

; ---------------------------------------------------------------- guns
; The guns need shells (SHELL_STEEL steel each, at the
; artillery node's workbench), reload after each shot and want a spotter; the player
; is told every time they fire and why they cannot (holotape order screen, Sectors).
ObjectReference Function GunsWorkbench()
    return NodeRef(DPLC:Plugin.ArtilleryNodeId())
EndFunction

Function UpdateShells()
    ObjectReference bench = GunsWorkbench()
    Form steel = Game.GetFormFromFile(STEEL_ID, "Fallout4.esm")
    int shells = 0
    if bench && steel
        shells = bench.GetItemCount(steel) / SHELL_STEEL
    endif
    DPLC:Plugin.SetArtilleryShells(shells)
EndFunction

Function OnArtilleryFired(int i)
    ObjectReference bench = GunsWorkbench()
    Form steel = Game.GetFormFromFile(STEEL_ID, "Fallout4.esm")
    if bench && steel
        bench.RemoveItem(steel, SHELL_STEEL, true)
    endif
    float[] n = DPLC:Plugin.EventBattleNumbers(i)
    int left = 0
    if n.Length > 0
        left = n[0] as int
    endif
    string node = DPLC:Plugin.EventNodeId(i)
    string place = "the road"
    if node != ""
        place = DPLC:Plugin.NodeName(node)
    elseif DPLC:Plugin.EventZone(i) >= 0
        place = DPLC:Plugin.ZoneName(DPLC:Plugin.EventZone(i))
    endif
    Debug.Notification("Castle guns fired near " + place + ". Shells left: " + left + ".")
EndFunction

; A crushed uprising is punished hard (uprisings are
; battles in rounds the player may join in 3D; see StartOccupierFight). REPRISAL_MIN to
; REPRISAL_MAX generic settlers die (never unique, essential, companions or the
; player's followers); the workshop's own OnDeath handling removes them.
int REPRISAL_MIN = 1 Const
int REPRISAL_MAX = 2 Const

Function Reprisal(string asNode, string asName)
    ObjectReference workbench = NodeRef(asNode)
    WorkshopScript ws = workbench as WorkshopScript
    if !ws || !ws.WorkshopParent
        return
    endif
    ObjectReference[] linked = workbench.GetRefsLinkedToMe(ws.WorkshopParent.WorkshopItemKeyword)
    Actor[] victims = new Actor[0]
    int k = 0
    while k < linked.Length
        Actor a = linked[k] as Actor
        if a && (a as WorkshopNPCScript) && !(a as CompanionActorScript) && !a.IsDead() && !a.IsDisabled() && !a.IsEssential() && !a.IsPlayerTeammate()
            ActorBase base = a.GetLeveledActorBase()
            if base && !base.IsUnique() && victims.Length < 100
                victims.Add(a)
            endif
        endif
        k += 1
    endwhile
    int n = Utility.RandomInt(REPRISAL_MIN, REPRISAL_MAX)
    if n > victims.Length
        n = victims.Length
    endif
    int killed = 0
    while killed < n
        int pick = Utility.RandomInt(0, victims.Length - 1)
        victims[pick].Kill()
        victims.Remove(pick)
        killed += 1
    endwhile
    DPLC:Plugin.NoteDiagnostic("Reprisal at " + asNode + ": " + killed + " killed of " + (killed + victims.Length) + " generic settlers")
    if killed > 0
        Debug.Notification("Reprisal at " + asName + ": " + killed + " settlers killed.")
    endif
EndFunction

; Occupied settlements on the Pip-Boy: their workshops in the Liberate objective's
; collection alias, their map markers renamed "<Name> - OCCUPIED". Called on
; occupation/liberation events and after every load (marker names are not saved).
Function RefreshOccupied()
    RefCollectionAlias occupied = GetAlias(OCCUPIED_ALIAS) as RefCollectionAlias
    if occupied
        occupied.RemoveAll()
    endif
    int shown = 0
    int count = DPLC:Plugin.DestinationCount("")
    int i = 0
    while i < count
        string node = DPLC:Plugin.DestinationAt("", i)
        bool isOccupied = DPLC:Plugin.SettlementOccupied(node)
        Location loc = NodeLocation(node)
        ObjectReference workshop = NodeRef(node)
        if loc
            ObjectReference marker = None
            WorkshopScript ws = workshop as WorkshopScript
            if ws
                marker = ws.myMapMarker
            endif
            DPLC:Plugin.MarkOccupied(loc, marker, isOccupied)
        endif
        if isOccupied && occupied && workshop
            occupied.AddRef(workshop)
            shown += 1
        endif
        i += 1
    endwhile
    ; The Pip-Boy copies marker names at load, so a rename shows only after the next
    ; load. Rebuilding its map data (RefreshPipboyMap) froze the Pip-Boy: not used.
    if shown > 0
        SetObjectiveCompleted(LIBERATE_OBJECTIVE, false)
        SetObjectiveDisplayed(LIBERATE_OBJECTIVE, true)
    else
        SetObjectiveDisplayed(LIBERATE_OBJECTIVE, false)
    endif
EndFunction

; ---------------------------------------------------------------- defending in person
; Answering Defend shows "Defend <Name>" with a marker on its workbench: completed
; when the attack is beaten off, failed when the settlement falls. Getting there
; before the deadline brings the attackers in (spawned around the settlement, deleted
; afterwards) and that fight decides; settlers and turrets help (it is still ours).
; Leaving early hands the rest back to the simulation. One settlement at a time.
string DefendNode = ""
Actor[] DefendAttackers
bool DefendEngaged = false
int ATTACKERS_MIN = 3 Const
int ATTACKERS_MAX = 8 Const

Function StartDefense(string asNode, Location akLoc, bool abForce = false)
    if !abForce && DefendNode != "" && DefendNode != asNode && DPLC:Plugin.SettlementUnderAttack(DefendNode)
        Debug.Notification("Already defending " + DPLC:Plugin.NodeName(DefendNode) + ".")
        return
    endif
    ObjectReference workshop = NodeRef(asNode)
    ReferenceAlias target = GetAlias(DEFEND_TARGET_ALIAS) as ReferenceAlias
    LocationAlias where = GetAlias(DEFEND_LOCATION_ALIAS) as LocationAlias
    if !workshop || !target || !where
        return
    endif
    DefendNode = asNode
    DefendEngaged = false
    target.ForceRefTo(workshop)
    if akLoc
        where.ForceLocationTo(akLoc)
    endif
    DPLC:Plugin.SetAliasText(self, DEFEND_LOCATION_ALIAS, akLoc)
    SetObjectiveCompleted(DEFEND_OBJECTIVE, false)
    SetObjectiveFailed(DEFEND_OBJECTIVE, false)
    SetObjectiveDisplayed(DEFEND_OBJECTIVE, true, true)
EndFunction

; Seen in game 2026-11-06: the player went to a settlement under attack, waited, no
; one came, and it fell. The fight only started for the settlement answered with
; "Defend" (a second attack at the same time, or a menu closed another way, left it
; untracked). Now walking into any settlement under attack makes it the one defended.
Location DefendScanAt = None
bool DefendRescan = true
bool DefendDiagDone = false

Function CheckDefenseHere()
    if DefendEngaged
        return
    endif
    Location here = Me().GetCurrentLocation()
    if !here || (here == DefendScanAt && !DefendRescan)
        return
    endif
    DefendScanAt = here
    DefendRescan = false
    int count = DPLC:Plugin.DestinationCount("")
    int i = 0
    while i < count
        string node = DPLC:Plugin.DestinationAt("", i)
        if node != DefendNode && DefenseOn(node) && DPLC:Plugin.LocationWithin(here, NodeLocation(node))
            DPLC:Plugin.NoteDiagnostic("Player is at " + node + " under attack: defending it")
            StartDefense(node, NodeLocation(node), true)
            return
        endif
        i += 1
    endwhile
EndFunction

; An attack coming, or (seen 2026-11-15 at Graygarden) its defence already fought out in
; rounds because it came due while the player was away: either way walking in fights it.
bool Function DefenseOn(string asNode)
    return DPLC:Plugin.SettlementUnderAttack(asNode) || DPLC:Plugin.SettlementBattle(asNode) > 0
EndFunction

int DefendBattle = 0         ; the battle in rounds taken into 3D, 0 for an attack not yet due
float DefendBattleEnemy = 0.0

Function CheckDefense()
    CheckDefenseHere()
    if DefendNode == ""
        return
    endif
    if !DefenseOn(DefendNode)
        if !DefendEngaged
            return  ; the settlement event (held / fallen) ends it
        endif
        EndDefense()
        return
    endif
    bool here = DPLC:Plugin.LocationWithin(Me().GetCurrentLocation(), NodeLocation(DefendNode))
    if !DefendEngaged
        if here
            StartDefenseFight()
        endif
        return
    endif
    ObjectReference workshop = NodeRef(DefendNode)
    string enemy = DPLC:Plugin.SettlementEnemy(DefendNode)
    UpdateDefenseMorale(workshop, enemy)
    int dead = DeadIn(DefendAttackers)
    int alive = StillFighting(DefendAttackers, workshop, DefendBroken, FLEE_DEFENSE)
    if alive == 0
        if DefendBroken
            CountEscapees(DefendAttackers, workshop, enemy)
        endif
        if DefendBattle > 0
            DPLC:Plugin.ResolveBattle3D(DefendBattle, 0.0, DefendBattleEnemy, 1)  ; won: the battle ends, SettlementHeld follows
            DefendBattle = 0
        else
            DPLC:Plugin.ResolveSettlementBattle(DefendNode, true)  ; SettlementHeld follows
        endif
    elseif !here
        ; Left during the fight: the simulation fights the rest.
        float share = 0.0
        if DefendAttackers.Length > 0
            share = dead as float / DefendAttackers.Length as float
        endif
        if DefendBattle > 0
            DPLC:Plugin.ResolveBattle3D(DefendBattle, 0.0, DefendBattleEnemy * share, 0)  ; the rounds go on
            DefendBattle = 0
        else
            DPLC:Plugin.DamageAttackers(DefendNode, share)
            DPLC:Plugin.PlayerDefendsSettlement(DefendNode, false)
        endif
        DeleteDefenseSpawns()
        DefendEngaged = false
    endif
EndFunction

Function StartDefenseFight()
    ObjectReference workshop = NodeRef(DefendNode)
    if !workshop || !workshop.Is3DLoaded()
        if !DefendDiagDone
            DefendDiagDone = true
            DPLC:Plugin.NoteDiagnostic("Defense of " + DefendNode + " waits: workbench found " + (workshop != None) + ", loaded false")
        endif
        return  ; next tick, once the cell is loaded
    endif
    DefendDiagDone = false
    string enemy = DPLC:Plugin.SettlementEnemy(DefendNode)
    ActorBase base = EnemyBase(enemy)
    DPLC:Plugin.NoteDiagnostic("Defense of " + DefendNode + " starts: " + enemy)
    int n = 0
    DefendBattle = 0
    if DPLC:Plugin.SettlementUnderAttack(DefendNode)
        n = Math.Ceiling(DPLC:Plugin.SettlementAttackers(DefendNode))
        DPLC:Plugin.PlayerDefendsSettlement(DefendNode, true)
    else
        ; already fought in rounds: the rounds wait while the player fights it here
        int battle = DPLC:Plugin.SettlementBattle(DefendNode)
        float[] st = DPLC:Plugin.BattleState(battle)
        if battle <= 0 || st.Length < 5 || !DPLC:Plugin.TakeBattle3D(battle)
            DPLC:Plugin.NoteDiagnostic("Defense of " + DefendNode + ": its battle could not be taken")
            return
        endif
        DefendBattle = battle
        DefendBattleEnemy = st[4]
        n = Math.Ceiling(st[4])
    endif
    if n < ATTACKERS_MIN
        n = ATTACKERS_MIN
    elseif n > ATTACKERS_MAX
        n = ATTACKERS_MAX
    endif
    DefendEngaged = true
    DefendBroken = false
    DefendWaveCalled = false
    DefendWave2 = 0
    if enemy == "gunners" && n >= 4
        DefendWave2 = n / 3  ; held back: the leader radios for them
        n -= DefendWave2
    endif
    ; They come from outside, from their own sector's side.
    ; Seen in game 2026-11-13 (Warwick): they appeared in plain view. Now farther out, and
    ; they walk in.
    DefendAttackers = SpawnGroup(workshop, enemy, n, SideOfHome(workshop, enemy), 3500.0, 4500.0, Me())
    Debug.Notification("The " + enemy + " are attacking " + DPLC:Plugin.NodeName(DefendNode) + "!")
EndFunction

bool DefendBroken = false
bool DefendWaveCalled = false
int DefendWave2 = 0

Function UpdateDefenseMorale(ObjectReference akWorkshop, string asEnemy)
    if !akWorkshop || DefendAttackers.Length == 0
        return
    endif
    bool leaderDown = asEnemy == "gunners" && DefendAttackers[0] && DefendAttackers[0].IsDead()
    ; Seen 2026-11-13 (Warwick): the second wave came after the first had broken and was
    ; dead, which read as a respawn. A broken group calls no one.
    if !DefendBroken && !DefendWaveCalled && DefendWave2 > 0 && !leaderDown && DeadIn(DefendAttackers) * 2 >= DefendAttackers.Length
        DefendWaveCalled = true
        Actor[] more = SpawnGroup(akWorkshop, asEnemy, DefendWave2, SideOfHome(akWorkshop, asEnemy), 4000.0, 5000.0, Me(), DefendAttackers.Length)
        int k = 0
        while k < more.Length
            DefendAttackers.Add(more[k])
            k += 1
        endwhile
        Debug.Notification("The Gunner leader radios for help. More are coming!")
    endif
    if !DefendBroken && (leaderDown || ((DefendWaveCalled || DefendWave2 == 0) && GroupShouldBreak(DefendAttackers, asEnemy, false)))
        DefendBroken = true
        BreakGroup(DefendAttackers, FLEE_DEFENSE, akWorkshop, SideOfHome(akWorkshop, asEnemy), asEnemy == "gunners")
        AnnounceBreak(asEnemy, leaderDown)
    endif
EndFunction

Function DeleteDefenseSpawns()
    int k = 0
    while k < DefendAttackers.Length
        if DefendAttackers[k]
            DefendAttackers[k].Delete()  ; dead or alive: no save bloat
        endif
        k += 1
    endwhile
    DefendAttackers = new Actor[0]
EndFunction

; The objective keeps its completed / failed mark in the Pip-Boy; the marker goes.
Function EndDefense()
    DeleteDefenseSpawns()
    DefendEngaged = false
    DefendNode = ""
    DefendBattle = 0
    ReferenceAlias target = GetAlias(DEFEND_TARGET_ALIAS) as ReferenceAlias
    if target
        target.Clear()
    endif
EndFunction

; Same menu as a sector attack (its text names <Alias=WarSector>): Defend or Withdraw.
Function OnSettlementAttacked(int i, string asNode, string asName)
    if !DPLC:Plugin.SettlementUnderAttack(asNode)
        return  ; already settled (withdrawn, or fought while waiting): its own event reports it
    endif
    DefendRescan = true  ; the player may already be standing in it
    string scouts = DPLC:Plugin.EventNote(i)
    if scouts != ""
        Debug.Notification(scouts)  ; the enemy's plan, seen coming
    endif
    float hours = DPLC:Plugin.EventHoldHours(i)
    if !DPLC_ZoneAttackMenu
        Debug.Notification("Attack on " + asName + " in " + (hours as int) + " h.")
        return
    endif
    LocationAlias sector = GetAlias(WAR_SECTOR_ALIAS) as LocationAlias
    Location loc = NodeLocation(asNode)
    if sector && loc
        sector.ForceLocationTo(loc)
    endif
    DPLC:Plugin.SetAliasText(self, WAR_SECTOR_ALIAS, loc)
    if DPLC_ZoneAttackMenu.Show(DPLC:Plugin.EventWinChance(i) * 100.0, hours) == 1
        DPLC:Plugin.WithdrawSettlement(asNode)  ; SettlementOccupied (withdrawn) follows
    else
        StartDefense(asNode, loc)
    endif
EndFunction

; Liberating in person: walking into an occupied settlement brings its occupiers out
; around the workbench (spawned, deleted afterwards). All dead = liberated; leaving
; early counts the dead as a share of the occupiers.
; Package A: during the fight the settlers are locked
; up (disabled) and the turrets are off (unconscious; disabled if that fails), until
; the fight ends either way. Once half the occupiers are dead the settlers may break
; out and join in: BREAKOUT_BASE + (Happiness - 50) / 100, + BREAKOUT_MINUTEMEN when
; Minutemen are with the player. Turrets stay off until the fight is over.
string OccupiedNode = ""
Actor[] OccupierActors
bool OccupyBroken = false  ; the occupiers lost their nerve (morale in 3D)
int OCCUPIERS_MIN = 3 Const
int OCCUPIERS_MAX = 8 Const
Actor[] CaptiveSettlers
Actor[] TurretsOff     ; unconscious
Actor[] TurretsHidden  ; disabled (SetUnconscious refused)
bool BreakoutRolled = false
bool BarricadeTried = false  ; the barricade went up (or was tried) in this fight
float BREAKOUT_BASE = 0.3 Const
float BREAKOUT_MINUTEMEN = 0.25 Const
float ALLY_RADIUS = 4000.0 Const
int MINUTEMEN_FACTION = 0x00068043 Const  ; MinutemenFaction, Fallout4.esm

Function CheckOccupied()
    if OccupiedNode == "" && DPLC:Plugin.OccupiedCount() <= 0
        return
    endif
    Actor player = Me()
    Location here = player.GetCurrentLocation()
    if OccupiedNode != ""
        if !DPLC:Plugin.LocationWithin(here, OccupyLoc) && PlayerDist(OccupyX, OccupyY) > OCCUPIED_NEAR + 1000.0
            EndOccupierFight()  ; left before it was over
            return
        endif
        ObjectReference bench = OccupyBench
        string enemy = OccupyEnemy
        OccupyTicks += 1
        if !OccupyBroken && bench && GroupShouldBreak(OccupierActors, enemy, enemy == "gunners")
            OccupyBroken = true
            BreakGroup(OccupierActors, FLEE_OCCUPIERS, bench, SideOfHome(bench, enemy), enemy == "gunners")
            AnnounceBreak(enemy, enemy == "gunners" && OccupierActors[0] && OccupierActors[0].IsDead())
        endif
        ; Measured 2026-11-13: ~450 ms a tick during this fight. The full check (each
        ; fighter's distance, sight, state) runs every other tick.
        int alive = 1
        if OccupyTicks % 2 == 0
            alive = StillFighting(OccupierActors, bench, OccupyBroken, FLEE_OCCUPIERS)
        endif
        if alive == 0
            if OccupyBroken
                CountEscapees(OccupierActors, bench, enemy)
            endif
            EndOccupierFight()  ; DamageOccupiers(1.0): SettlementLiberated follows
        elseif !BreakoutRolled && (OccupierActors.Length - alive) * 2 >= OccupierActors.Length
            RollBreakout()
        endif
        ; Seen in game 2026-11-11: an uprising that began while the player was already
        ; there (the console, or the off-screen roll) never raised the barricade: it was
        ; only raised when he arrived during one. Now it goes up as soon as they rise.
        if bench && !BarricadeTried && (!BarricadePieces || BarricadePieces.Length == 0) && DPLC:Plugin.SettlementUprisingUnderWay(OccupiedNode)
            BarricadeTried = true
            BreakoutRolled = true
            FreeCaptives()
            Barricaders = SettlersOf(bench)
            RaiseBarricade(bench, enemy)
            Debug.Notification("The settlers of " + DPLC:Plugin.NodeName(OccupiedNode) + " rise!")
        endif
        if Barricaders && Barricaders.Length > 0
            HoldBarricade(Barricaders, OccupierActors)
        endif
        return
    endif
    ; Seen 2026-11-13 (Finch Farm): the player was there and no fight started. The game's
    ; Location may not be the settlement's at its edge; being near the workbench counts too.
    int count = DPLC:Plugin.DestinationCount("")
    int i = 0
    while i < count
        string node = DPLC:Plugin.DestinationAt("", i)
        if DPLC:Plugin.SettlementOccupied(node)
            float[] at = DPLC:Plugin.NodePosition(node)
            bool near = at.Length >= 2 && PlayerDist(at[0], at[1]) <= OCCUPIED_NEAR
            if near || (here && DPLC:Plugin.LocationWithin(here, NodeLocation(node)))
                StartOccupierFight(node)
                return
            endif
        endif
        i += 1
    endwhile
EndFunction

; Seen in game 2026-11-13 (Jamaica Plain): the army sent to liberate it vanished and the
; player fought alone. The liberation is fought here, not as a 3D battle, so the men
; had nothing to join. Now the Minutemen of a liberation battle under way at this
; settlement come in with the player (up to LIBERATORS_MAX), and a column arriving
; during the fight joins it (CheckBattle3D hands it over).
int LIBERATORS_MAX = 6 Const
Actor[] OccupyAllies
ObjectReference OccupyBench  ; the fight's workbench, location and enemy, found once
Location OccupyLoc
string OccupyEnemy = ""
int OccupyTicks = 0

Function SpawnLiberators(string asNode)
    OccupyAllies = new Actor[0]
    float ours = 0.0
    int[] ids = DPLC:Plugin.BattleIds()
    int i = 0
    while i < ids.Length && ours < 1.0
        if DPLC:Plugin.BattlePlace(ids[i]) == asNode
            float[] s = DPLC:Plugin.BattleState(ids[i])
            if s.Length >= 6
                ours = s[3]
            endif
        endif
        i += 1
    endwhile
    int men = Math.Ceiling(ours)
    if men > LIBERATORS_MAX
        men = LIBERATORS_MAX
    endif
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    Actor player = Me()
    int k = 0
    while soldier && k < men
        Actor man = player.PlaceActorAtMe(soldier)
        if man
            man.MoveTo(player, Utility.RandomFloat(-500.0, 500.0), Utility.RandomFloat(-500.0, 500.0), 0.0)
            man.MoveToNearestNavmeshLocation()
            OccupyAllies.Add(man)
        endif
        k += 1
    endwhile
    if OccupyAllies.Length > 0
        StartFighting(OccupyAllies, OccupierActors)
        Debug.Notification(OccupyAllies.Length + " of our men are with you.")
    endif
EndFunction

float OCCUPIED_NEAR = 2500.0 Const  ; this close to an occupied workbench starts its fight
float OccupyX = 0.0
float OccupyY = 0.0
string OccupyWaitLogged = ""

Function StartOccupierFight(string asNode)
    ObjectReference workbench = NodeRef(asNode)
    if !workbench || !workbench.Is3DLoaded()
        if OccupyWaitLogged != asNode
            OccupyWaitLogged = asNode
            DPLC:Plugin.NoteDiagnostic("Occupier fight at " + asNode + " waits: workbench found " + (workbench != None) + ", loaded false")
        endif
        return  ; next tick, once the cell is loaded
    endif
    OccupyWaitLogged = ""
    float[] spot = DPLC:Plugin.NodePosition(asNode)
    if spot.Length >= 2
        OccupyX = spot[0]
        OccupyY = spot[1]
    endif
    DPLC:Plugin.NoteDiagnostic("Occupier fight starts at " + asNode)
    string enemy = DPLC:Plugin.SettlementEnemy(asNode)
    ActorBase base = EnemyBase(enemy)
    int n = Math.Ceiling(DPLC:Plugin.Occupiers(asNode))
    if n < OCCUPIERS_MIN
        n = OCCUPIERS_MIN
    elseif n > OCCUPIERS_MAX
        n = OCCUPIERS_MAX
    endif
    OccupiedNode = asNode
    OccupyBench = workbench
    OccupyLoc = NodeLocation(asNode)
    OccupyEnemy = enemy
    OccupyTicks = 0
    OccupierActors = new Actor[0]
    ; During an uprising the settlers are already fighting: only the turrets go off.
    bool uprising = DPLC:Plugin.SettlementUprisingUnderWay(asNode)
    BreakoutRolled = uprising
    DPLC:Plugin.PlayerDefendsSettlement(asNode, true)  ; the sim waits (no uprising, or it pauses)
    LockUpSettlement(workbench, !uprising)
    int k = 0
    while k < n
        Actor a = workbench.PlaceActorAtMe(base)
        if a
            float angle = Utility.RandomFloat(0.0, 360.0)
            float dist = Utility.RandomFloat(400.0, 1500.0)
            a.MoveTo(workbench, dist * Math.Cos(angle), dist * Math.Sin(angle), 0.0)
            OccupierActors.Add(a)
        endif
        k += 1
    endwhile
    SpawnLiberators(asNode)
    if uprising
        Debug.Notification("The settlers of " + DPLC:Plugin.NodeName(asNode) + " are fighting. Help them!")
        Barricaders = SettlersOf(workbench)
        BarricadeTried = true
        RaiseBarricade(workbench, enemy)
    else
        Debug.Notification("The " + enemy + " hold " + DPLC:Plugin.NodeName(asNode) + ".")
    endif
EndFunction

Function EndOccupierFight()
    int m = 0
    while OccupyAllies && m < OccupyAllies.Length
        Linger(OccupyAllies[m])  ; they stay until out of sight
        m += 1
    endwhile
    OccupyAllies = new Actor[0]
    BarricadeTried = false
    LowerBarricade()
    Barricaders = new Actor[0]
    int dead = 0
    int k = 0
    while k < OccupierActors.Length
        if OccupierActors[k]
            if OccupierActors[k].IsDead() || OccupyBroken  ; those who ran count as gone
                dead += 1
            endif
            OccupierActors[k].Delete()  ; dead or alive: no save bloat
        endif
        k += 1
    endwhile
    ReleaseSettlement()
    DPLC:Plugin.PlayerDefendsSettlement(OccupiedNode, false)
    if OccupierActors.Length > 0 && dead > 0
        DPLC:Plugin.DamageOccupiers(OccupiedNode, dead as float / OccupierActors.Length as float)
    endif
    OccupierActors = new Actor[0]
    OccupiedNode = ""
    OccupyBroken = false
EndFunction

; Settlers locked up, turrets off: everything linked to the workbench that is an actor.
; Settlers carry WorkshopNPCScript; turrets do not. The player's companion is left.
; abSettlers false: settlers stay out (an uprising), only the turrets go off.
Function LockUpSettlement(ObjectReference akWorkbench, bool abSettlers)
    ReleaseSettlement()  ; anything left from an earlier fight
    WorkshopScript ws = akWorkbench as WorkshopScript
    if !ws || !ws.WorkshopParent
        return
    endif
    ObjectReference[] linked = akWorkbench.GetRefsLinkedToMe(ws.WorkshopParent.WorkshopItemKeyword)
    Actor player = Me()
    int k = 0
    while k < linked.Length
        Actor a = linked[k] as Actor
        ; Measured 2026-11-13: 11.6 s to start the fight at Jamaica Plain. Settlers are
        ; checked only for what matters (a companion, already hidden), turrets not at all.
        if a && a != player
            if a as WorkshopNPCScript
                if abSettlers && !a.IsPlayerTeammate() && !a.IsDisabled()
                    a.Disable()
                    CaptiveSettlers.Add(a)
                endif
            elseif a.SetUnconscious(true)
                TurretsOff.Add(a)
            else
                a.Disable()
                TurretsHidden.Add(a)
            endif
        endif
        k += 1
    endwhile
    DPLC:Plugin.NoteDiagnostic("Locked up at " + OccupiedNode + ": " + CaptiveSettlers.Length + " settlers, turrets " + TurretsOff.Length + " off, " + TurretsHidden.Length + " hidden")
EndFunction

; Back as they were. Also called on load if a fight was cut short (see Boot).
Function ReleaseSettlement()
    FreeCaptives()
    int k = 0
    while TurretsOff && k < TurretsOff.Length
        if TurretsOff[k]
            TurretsOff[k].SetUnconscious(false)
        endif
        k += 1
    endwhile
    k = 0
    while TurretsHidden && k < TurretsHidden.Length
        if TurretsHidden[k]
            TurretsHidden[k].Enable()
        endif
        k += 1
    endwhile
    TurretsOff = new Actor[0]
    TurretsHidden = new Actor[0]
EndFunction

Actor[] Barricaders  ; settlers fighting from the barricade (uprising or break-out)

; The settlers (WorkshopNPCScript) linked to a workbench, alive and there.
Actor[] Function SettlersOf(ObjectReference akWorkbench)
    Actor[] out = new Actor[0]
    WorkshopScript ws = akWorkbench as WorkshopScript
    if !ws || !ws.WorkshopParent
        return out
    endif
    ObjectReference[] linked = akWorkbench.GetRefsLinkedToMe(ws.WorkshopParent.WorkshopItemKeyword)
    int k = 0
    while k < linked.Length && out.Length < 64
        Actor a = linked[k] as Actor
        if a && (a as WorkshopNPCScript) && !a.IsDead() && !a.IsDisabled() && !a.IsPlayerTeammate()
            out.Add(a)
        endif
        k += 1
    endwhile
    return out
EndFunction

Function FreeCaptives()
    int k = 0
    while CaptiveSettlers && k < CaptiveSettlers.Length
        if CaptiveSettlers[k]
            CaptiveSettlers[k].Enable()
        endif
        k += 1
    endwhile
    CaptiveSettlers = new Actor[0]
EndFunction

; Once per fight, when half the occupiers are dead.
Function RollBreakout()
    BreakoutRolled = true
    if !CaptiveSettlers || CaptiveSettlers.Length == 0
        return
    endif
    float happiness = 50.0
    WorkshopScript ws = NodeRef(OccupiedNode) as WorkshopScript
    if ws && ws.WorkshopParent
        WorkshopParentScript wp = ws.WorkshopParent
        happiness = ws.GetValue(wp.WorkshopRatings[wp.WorkshopRatingHappiness].resourceValue)
    endif
    float chance = BREAKOUT_BASE + (happiness - 50.0) / 100.0
    Faction minutemen = Game.GetFormFromFile(MINUTEMEN_FACTION, "Fallout4.esm") as Faction
    int allies = DPLC:Plugin.AlliesNear(minutemen, Me(), ALLY_RADIUS)
    if allies > 0
        chance += BREAKOUT_MINUTEMEN
    endif
    if chance < 0.05
        chance = 0.05
    elseif chance > 0.9
        chance = 0.9
    endif
    bool out = Utility.RandomFloat(0.0, 1.0) < chance
    DPLC:Plugin.NoteDiagnostic("Breakout at " + OccupiedNode + ": happiness " + happiness + ", Minutemen " + allies + " (faction found " + (minutemen != None) + "), chance " + chance + ", " + out)
    if out
        ; A break-out is not an uprising: they just join the fight (the barricade goes up
        ; only when the settlers rise by themselves).
        Actor[] freed = new Actor[0]
        AddAll(freed, CaptiveSettlers)
        FreeCaptives()
        StartFighting(freed, OccupierActors)
        Debug.Notification("The settlers broke out and joined the fight!")
    endif
EndFunction

; ---------------------------------------------------------------- lair sweep
; A lair taken by an ordered assault while the player was
; away is found with its generic enemies dead. Named, unique, essential and quest
; actors are left alone. While a lair waits for its sweep, every tick kills whichever
; of its generic enemies are loaded, exactly as DPLC:Debug.Sweep does (seen working).
; It does not ask the game whether the lair is "loaded" or where the player stands:
; both missed in game (at Corvega the player stood in "Lexington", and the automatic
; check never started). Interior cells load later, so the sweep only ends a game
; day after its last kill; the lair is then marked cleared for the game, so a later
; respawn is a counterattack as usual. A few lairs at most, one native call each.
; Plain variables only (an earlier version kept per-lair arrays and silently did
; nothing in game). One sweep is tracked at a time; there are only a few lairs.
string SweepActive = ""        ; lair whose sweep has killed someone, "" if none
float SweepLastKillDay = 0.0
float SWEEP_DONE_DAYS = 1.0 Const
bool SweepDiagDone = false     ; one diagnostic line per load (reset in Boot)

int SweepTicks = 0

Function CheckSweep()
    if DPLC:Plugin.SweepPendingCount() <= 0
        SweepActive = ""
        return
    endif
    ; Seen in game 2026-11-13: raiders kept shooting from beyond the sweep's reach until
    ; the player walked right up. Sectors are swept every tick, wider; lairs every third.
    CheckZoneSweeps()
    SweepTicks += 1
    if SweepTicks < 3
        return
    endif
    SweepTicks = 0
    float today = Utility.GetCurrentGameTime()
    int count = DPLC:Plugin.LairCount()
    int i = 0
    while i < count
        string lair = DPLC:Plugin.LairAt(i)
        if DPLC:Plugin.LairNeedsSweep(lair)
            Location lairLoc = NodeLocation(lair)
            if !SweepDiagDone
                SweepDiagDone = true
                DPLC:Plugin.NoteDiagnostic("Sweep waiting: " + lair + ", location found " + (lairLoc != None) + ", active '" + SweepActive + "'")
            endif
            int killed = 0
            if lairLoc
                killed = SweepNow(lairLoc, lair)
            endif
            if killed > 0
                if SweepActive != lair
                    DPLC:Plugin.NoteDiagnostic("Sweep started: " + lair)
                endif
                SweepActive = lair
                SweepLastKillDay = today
            elseif SweepActive == lair && today - SweepLastKillDay >= SWEEP_DONE_DAYS
                if lairLoc
                    lairLoc.SetCleared(true)
                endif
                DPLC:Plugin.LairSwept(lair)
                DPLC:Plugin.NoteDiagnostic("Sweep done: " + lair)
                SweepActive = ""
            endif
        endif
        i += 1
    endwhile
EndFunction

; Kills the generic enemies loaded in the lair, and those of its sector's faction
; around it (they need not stand inside the Location, nor have seen the player);
; returns how many.
int Function SweepNow(Location akLair, string asLair = "")
    int zone = ZoneOfLairNode(asLair)
    Faction who = None
    if zone >= 0
        who = Game.GetFormFromFile(FactionFormOf(DPLC:Plugin.ZoneFaction(zone)), "Fallout4.esm") as Faction
    endif
    Actor[] targets = ActorsOf(DPLC:Plugin.SweepTargets(akLair, who))
    if zone >= 0
        float[] area = DPLC:Plugin.ZoneArea(zone)
        if area.Length >= 3 && who
            float reach = area[2]
            if reach > LAIR_SWEEP_REACH
                reach = LAIR_SWEEP_REACH
            endif
            AddAll(targets, ActorsOf(DPLC:Plugin.SweepTargetsNear(area[0], area[1], reach, who)))
        endif
    endif
    return KillAll(targets)
EndFunction

float LAIR_SWEEP_REACH = 4000.0 Const

; The sector a lair node feeds, -1 if none.
int Function ZoneOfLairNode(string asLair)
    if asLair == ""
        return -1
    endif
    int count = DPLC:Plugin.ZoneCount()
    int i = 0
    while i < count
        if DPLC:Plugin.ZoneLair(i) == asLair
            return i
        endif
        i += 1
    endwhile
    return -1
EndFunction

; Sectors with no lair node (Lexington, the creature sectors): swept by their own
; Location, else around their centre (generic enemies of their faction), once the
; player is in the sector; done after SWEEP_DONE_DAYS with nobody left to kill.
float[] ZoneSweepLastKill  ; by zone index, game day of the last kill (0 = not started)
float ZONE_SWEEP_NEAR = 3000.0 Const  ; the sweep is counted done only this close (it saw the place)
; Seen 2026-11-15: the sweep still waited for the player to walk up. It kills whoever is
; loaded as soon as the place's cells load (about two cells round the player), out of sight.
float ZONE_SWEEP_LOADED = 12000.0 Const

Function CheckZoneSweeps()
    int[] zones = DPLC:Plugin.SweepZones()
    if zones.Length == 0
        return
    endif
    if !ZoneSweepLastKill || ZoneSweepLastKill.Length < 128
        ZoneSweepLastKill = new float[128]
    endif
    Actor player = Me()
    float today = Utility.GetCurrentGameTime()
    int i = 0
    while i < zones.Length
        int zone = zones[i]
        float[] area = DPLC:Plugin.ZoneArea(zone)
        float away = 1000000000.0
        if area.Length >= 3
            away = PlayerDist(area[0], area[1]) - area[2]
        endif
        if area.Length >= 3 && zone < 128 && away <= ZONE_SWEEP_LOADED
            ; Its faction around the centre (seen 2026-11-12 at Back Street Apparel: by the
            ; Location alone the raiders outside it were never swept), plus whatever
            ; hostile stands in its Location (turrets).
            Location loc = ZoneLocation(zone)
            Faction who = Game.GetFormFromFile(FactionFormOf(DPLC:Plugin.ZoneFaction(zone)), "Fallout4.esm") as Faction
            Actor[] targets = ActorsOf(DPLC:Plugin.SweepTargetsNear(area[0], area[1], area[2] * 1.5 + 1500.0, who))
            if loc
                AddAll(targets, ActorsOf(DPLC:Plugin.SweepTargets(loc, who)))
            endif
            int killed = KillAll(targets, IsCreatureFaction(DPLC:Plugin.ZoneFaction(zone)))
            if killed > 0
                if ZoneSweepLastKill[zone] <= 0.0
                    DPLC:Plugin.NoteDiagnostic("Sweep started: zone " + DPLC:Plugin.ZoneName(zone))
                endif
                ZoneSweepLastKill[zone] = today
            elseif away > ZONE_SWEEP_NEAR
                ; loaded from afar: kills only; done is decided close by (all of it loaded)
            elseif ZoneSweepLastKill[zone] > 0.0 && today - ZoneSweepLastKill[zone] >= SWEEP_DONE_DAYS
                DPLC:Plugin.ZoneSwept(zone)
                ZoneSweepLastKill[zone] = 0.0
                DPLC:Plugin.NoteDiagnostic("Sweep done: zone " + DPLC:Plugin.ZoneName(zone))
            elseif ZoneSweepLastKill[zone] <= 0.0
                ZoneSweepLastKill[zone] = today  ; nobody there now: count from here
            endif
        endif
        i += 1
    endwhile
EndFunction

; Fallout4.esm faction of a simulation faction id (for the sweep around a centre).
int Function FactionFormOf(string asFaction)
    if asFaction == "gunners"
        return 0x00058303  ; GunnerFaction
    elseif asFaction == "supermutants"
        return 0x00058305  ; SuperMutantFaction
    elseif asFaction == "ghouls"
        return 0x00077C6C  ; FeralGhoulFaction
    elseif asFaction == "mirelurks"
        return 0x0002689D  ; MirelurkFaction
    elseif asFaction == "deathclaws"
        return 0x0001E722  ; DeathclawFaction
    elseif asFaction == "forged"
        return 0x0013101D  ; TheForgedFaction
    elseif asFaction == "cultists"
        return 0x0002FB84  ; ChildrenOfAtomFaction
    elseif asFaction == "synths"
        return 0x00083B31  ; SynthFaction
    endif
    return 0x0001CBED  ; RaiderFaction
EndFunction

int Function KillAll(Actor[] targets, bool abTakeAway = false)
    Keyword feral = Game.GetFormFromFile(0x0006B4F2, "Fallout4.esm") as Keyword  ; ActorTypeFeralGhoul
    if targets.Length > 0
        DPLC:Plugin.NoteDiagnostic("Sweep got: " + targets.Length)  ; the list reached Papyrus
    endif
    int killed = 0
    int k = 0
    ActorValue temper = Game.GetAggressionAV()
    while k < targets.Length
        Actor a = targets[k]
        if a && !a.IsDead() && !a.IsDisabled() && a.GetValue(temper) > 0.0  ; captives and workers stay
            ; Seen 2026-11-11 and 2026-11-12: the game crashed while a sweep killed feral
            ; ghouls at Lexington and Kendall (DPLC.log stopped before "Sweep killed"),
            ; never with raiders. Ghouls there lie in ambush furniture; one using
            ; furniture is taken away (disabled) instead of killed.
            DPLC:Plugin.NoteDiagnostic("Sweep step: " + a.GetFormID())  ; a crash here names the actor
            if abTakeAway || a.GetSitState() != 0 || a.HasKeyword(feral)  ; creatures: always taken away
                a.Disable()
            else
                a.Kill()
            endif
            killed += 1
        endif
        k += 1
    endwhile
    if killed > 0  ; 2026-11-11: a crash came right after a sweep; tells whether Kill() finished
        DPLC:Plugin.NoteDiagnostic("Sweep killed " + killed)
    endif
    return killed
EndFunction

bool Function IsCreatureFaction(string asFaction)
    return asFaction == "ghouls" || asFaction == "mirelurks" || asFaction == "deathclaws"
EndFunction

; ---------------------------------------------------------------- holotape orders
; Holotape only; the
; target starts at the nearest and "Next target" cycles, each choice moving a quest
; marker (objective 40) so the Pip-Boy map shows it; troops by presets; a confirm
; menu with C.H.A.S.E.'s win estimate before anything is sent. Plain system text:
; the writer's pages come later. DPLC:Holotape calls these from the menu items.
int Property ORDER_ASSAULT = 0 AutoReadOnly
int Property ORDER_RAID = 1 AutoReadOnly
int Property ORDER_LIBERATE = 2 AutoReadOnly
int Property ORDER_POST = 3 AutoReadOnly       ; attack an enemy checkpoint
int Property ORDER_DIVERSION = 4 AutoReadOnly  ; feint at an enemy sector
int OrderKind = 0
string[] OrderTargetIds
int OrderIndex = 0
int OrderPlan = 1        ; Flank
int OrderTroops = 10     ; > 0 a number, -1 half the pool, -2 all of it
int OrderBattleIndex = -1
int OrderBattlePlan = 1
int PLAN_COUNT = 9 Const
bool HolotapeGiven = false

; The holotape's menu items (fragments call DPLC:HoloMenu.Run(page, item)). Pages:
; 0 main, 1 orders, 2 battles, 3 reports; items are numbered as in the holotape.
Function HoloRun(int aiPage, int aiItem)
    ReadPlayerSpot()  ; the menus use the player's position too
    int id = aiItem
    ; The order and battle pages open the command window instead of message boxes.
    if aiPage == 1 || aiPage == 5
        OpenWindow(WINDOW_ORDER)
        return
    elseif aiPage == 2 || aiPage == 6
        OpenWindow(WINDOW_BATTLES)
        return
    endif
    if aiPage == 3
        id += 39
    elseif aiPage == 4
        id += 49
    elseif aiPage == 5
        HoloOrderPage(aiItem)  ; CK part J: the one-page order
        return
    elseif aiPage == 6
        HoloBattlePage(aiItem)
        return
    elseif aiPage == 7
        HoloCommandPage(aiItem)  ; CK part K: spies, front commander, reports
        return
    endif
    if aiPage == 0 && aiItem == 6
        HoloGarrisons()
        return
    endif
    ; 4 checkpoint here; 10-12 kind; 13 next target; 14 next plan; 15-19 troops;
    ; 20 send; 21 clear marker; 22 kind enemy post; 23 kind feint; 30 next battle;
    ; 31 next plan; 32 send plan; 33 retreat; 34-36 commander; 40-45 reports;
    ; 50 next site; 51 build; 52 automatic; 53 next own post; 54 blow it up.
    if id == 4
        HoloCheckpointHere()  ; 2026-11-12: anywhere on a road
    elseif id == 55
        HoloNextTier()        ; Checkpoints item 6 (CK part O)
    elseif id >= 10 && id <= 12
        HoloSetKind(id - 10)
    elseif id == 22
        HoloSetKind(ORDER_POST)
    elseif id == 23
        HoloSetKind(ORDER_DIVERSION)
    elseif id == 53
        HoloNextOwnPost()
    elseif id == 54
        HoloScuttle()
    elseif id == 13
        HoloNextTarget()
    elseif id == 14
        HoloNextPlan()
    elseif id == 15
        HoloSetTroops(5)
    elseif id == 16
        HoloSetTroops(10)
    elseif id == 17
        HoloSetTroops(20)
    elseif id == 18
        HoloSetTroops(-1)
    elseif id == 19
        HoloSetTroops(-2)
    elseif id == 20
        HoloSend()
    elseif id == 21
        HoloClearMarker()
    elseif id == 30
        HoloNextBattle()
    elseif id == 31
        HoloNextBattlePlan()
    elseif id == 32
        HoloSendBattlePlan()
    elseif id == 33
        HoloRetreat()
    elseif id >= 34 && id <= 36
        CommanderNow = id - 34
        DPLC:Terminal.SetCommander(CommanderNow)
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
        HoloNextSite()
    elseif id == 51
        HoloBuildSite()
    elseif id == 52
        HoloToggleAutoCheckpoints()
    endif
EndFunction

; ---------------------------------------------------------------- command window (2026-11-13)
; A player found the holotape confusing everywhere: every item popped a message box,
; targets and plans were cycled one at a time. The command window (Interface/
; DPLCMenu.swf: the game's own supply line menu with ui/vanilla's class, so its
; lists, fonts and button bar are the game's) shows everything at once: order kinds, every
; target and the plans that suit as lists to click, troops, the forecast and Send;
; a Battles page with the battles, a new plan, reinforce and retreat. The SWF only
; draws what WindowRender sends and reports clicks (external event DPLC_Menu).
; Opened by the holotape's Order and Battle items and by balance.json menuKey (F10);
; while the Pip-Boy or a terminal is up it opens once they are put away. If it does
; not answer within WINDOW_WAIT seconds the old message boxes are used.
string WINDOW_MENU = "DPLCMenu" Const
int WINDOW_TIMER = 3 Const        ; polls for the Pip-Boy to close
int WINDOW_CHECK_TIMER = 4 Const  ; did the window load?
float WINDOW_WAIT = 6.0 Const  ; the window says "ready" within about a second (30 frames)
int WINDOW_ORDER = 0 Const
int WINDOW_BATTLES = 1 Const
int WINDOW_MAP = 2 Const
int WindowScreen = 0
bool WindowWanted = false
bool WindowReady = false
int WindowPolls = 0
string WindowNote = ""
int WindowKey = 0

Function WindowSetup()
    if !UI.IsMenuRegistered(WINDOW_MENU)
        UI:MenuData data = new UI:MenuData
        ; Seen in game 2026-11-13: with F4SE's default flags (0x801849D) only a cursor
        ; showed and the window never ran: they include custom rendering (bit 15, how
        ; the Pip-Boy draws to its own screen) and assign-cursor-to-renderer (bit 16).
        ; A plain 2D menu now: pauses the game, cursor, menu controls, modal, no pause
        ; menu over it, cursor updates (1 + 4 + 8 + 16 + 128 + 1024).
        data.menuFlags = 0x49D
        data.extendedFlags = 2  ; F4SE: gamepad check; not the inherited colour (1): SetColor tints it once
        UI.RegisterCustomMenu(WINDOW_MENU, WINDOW_MENU, "root1", data)
    endif
    PadKeysOn = true
    PadKeys(false)  ; never left listening to the controller after a load
    RegisterForExternalEvent("DPLC_Menu", "OnDplcMenu")
    RegisterForExternalEvent("DPLC_MenuError", "OnDplcMenuError")
    if WindowKey > 0
        UnregisterForKey(WindowKey)
    endif
    WindowKey = DPLC:Plugin.MenuKey()
    if WindowKey > 0
        RegisterForKey(WindowKey)
    endif
EndFunction

; Controller buttons (F4SE key codes 266-281: d-pad, Start, Back, sticks, shoulders,
; A B X Y, triggers) are listened to only while the window is open and handed to it
; (root1.Pad); it skips a press the game already gave it itself.
int PAD_FIRST = 266 Const
int PAD_LAST = 281 Const
bool PadKeysOn = false

Function PadKeys(bool abOn)
    if abOn == PadKeysOn
        return
    endif
    PadKeysOn = abOn
    int k = PAD_FIRST
    while k <= PAD_LAST
        if abOn
            RegisterForKey(k)
        else
            UnregisterForKey(k)
        endif
        k += 1
    endwhile
EndFunction

Event OnKeyDown(int aiKeyCode)
    if aiKeyCode >= PAD_FIRST && aiKeyCode <= PAD_LAST
        if UI.IsMenuOpen(WINDOW_MENU)
            Var[] args = new Var[1]
            args[0] = aiKeyCode as float
            UI.Invoke(WINDOW_MENU, "root1.Pad", args)
        else
            PadKeys(false)
        endif
        return
    endif
    if aiKeyCode != WindowKey || WindowKey <= 0
        return
    endif
    if UI.IsMenuOpen(WINDOW_MENU)
        CloseWindow()
    elseif !Utility.IsInMenuMode()
        OpenWindow(WindowScreen)
    endif
EndEvent

bool Function GameMenuUp()
    return UI.IsMenuOpen("PipboyMenu") || UI.IsMenuOpen("TerminalMenu") || UI.IsMenuOpen("TerminalHolotapeMenu")
EndFunction

Function OpenWindow(int aiScreen)
    WindowScreen = aiScreen
    WindowNote = ""
    if !UI.IsMenuRegistered(WINDOW_MENU)
        WindowSetup()
    endif
    if GameMenuUp()
        WindowWanted = true
        WindowPolls = 0
        StartTimer(0.5, WINDOW_TIMER)
        Debug.Notification("C.H.A.S.E.: the command window opens when you put the Pip-Boy away.")
        return
    endif
    WindowWanted = false
    WindowReady = false
    UI.OpenMenu(WINDOW_MENU)
    ; Seen 2026-11-13: the window showed only a cursor and the check never came (timers
    ; stop while a menu is up). WaitMenuMode counts in menus too; the window's "ready"
    ; (OnDplcMenu) can come in meanwhile.
    ; Seen 2026-11-13 later: the window drew but its "ready" never came. Papyrus now
    ; also asks the window itself (root1.alive) and fills it either way; whether
    ; F4SE's object is there (clicks need it) goes to DPLC.log.
    float waited = 0.0
    while !WindowReady && waited < WINDOW_WAIT
        Utility.WaitMenuMode(0.1)  ; 0.5 until 2026-11-15 (the window sat empty for it)
        waited += 0.1
        if !WindowReady && UI.IsMenuOpen(WINDOW_MENU) && (UI.Get(WINDOW_MENU, "root1.alive") as bool)
            DPLC:Plugin.NoteDiagnostic("Command window up (asked), f4se seen: " + (UI.Get(WINDOW_MENU, "root1.f4seSeen") as bool))
            WindowReadyNow()
        endif
    endwhile
    if !WindowReady
        WindowFailed()
        return
    endif
    ; Without F4SE's object in the window its clicks never come as events: read them
    ; from the window instead while it stays open.
    ; Seen in game 2026-11-14: only the last click was read every 0.2 s, so two at
    ; once (Enter on a row and the Send button) lost one. The window queues them;
    ; each is taken off (root1.PopClick) and handled, then the page is drawn once.
    if !(UI.Get(WINDOW_MENU, "root1.f4seSeen") as bool)
        DPLC:Plugin.NoteDiagnostic("Command window: reading clicks from the window")
        while UI.IsMenuOpen(WINDOW_MENU)
            Utility.WaitMenuMode(0.1)
            int code = UI.Get(WINDOW_MENU, "root1.clickHead") as int
            bool draw = false
            bool closed = false
            while code > 0 && !closed
                UI.Invoke(WINDOW_MENU, "root1.PopClick")
                int r = HandleClick(code / 1000 - 10, code % 1000 - 1)
                if r == 2
                    closed = true
                else
                    draw = draw || r == 1
                    code = UI.Get(WINDOW_MENU, "root1.clickHead") as int
                endif
            endwhile
            if draw && !closed && UI.IsMenuOpen(WINDOW_MENU)
                WindowRender()
            endif
        endwhile
        if MarkerPending
            MarkOrderTarget()
        endif
    endif
EndFunction

; The window is up: colour, then the page.
Function WindowReadyNow()
    WindowReady = true
    PadKeys(true)
    Var[] color = new Var[1]
    color[0] = DPLC:Plugin.HudColor() as float  ; the player's HUD colour, like the Pip-Boy
    UI.Invoke(WINDOW_MENU, "root1.SetColor", color)
    WindowRender()
EndFunction

; A short line over the window for a few seconds (an order sent or refused).
Function WindowToast(string asText)
    if asText == "" || !UI.IsMenuOpen(WINDOW_MENU)
        return
    endif
    Var[] args = new Var[1]
    args[0] = asText
    UI.Invoke(WINDOW_MENU, "root1.Toast", args)
EndFunction

Function OnDplcMenuError(string asError)  ; the window's own error at start (F4SE external event)
    DPLC:Plugin.NoteDiagnostic("Command window error: " + asError)
EndFunction

Function WindowFailed()
    DPLC:Plugin.NoteDiagnostic("Command window did not load; message boxes instead")
    UI.CloseMenu(WINDOW_MENU)
    if WindowScreen == WINDOW_BATTLES
        HoloBattlePage(0)
    else
        ShowOrder()
    endif
EndFunction

Function CloseWindow()
    WindowReady = false
    PadKeys(false)
    UI.CloseMenu(WINDOW_MENU)
    if MarkerPending
        MarkOrderTarget()
    endif
EndFunction

; From OnTimer.
Function WindowTimer(int aiTimerID)
    if aiTimerID == WINDOW_TIMER && WindowWanted
        WindowPolls += 1
        if !GameMenuUp()
            OpenWindow(WindowScreen)
        elseif WindowPolls < 240  ; two minutes
            StartTimer(0.5, WINDOW_TIMER)
        else
            WindowWanted = false
        endif
    endif
EndFunction

Function OnDplcMenu(float afList, float afIndex)  ; F4SE external event (a function: new events need a native script)
    if HandleClick(afList as int, afIndex as int) == 1
        WindowRender()
    endif
EndFunction

; One click from the window: 0 nothing to draw, 1 draw the page again, 2 closed.
int Function HandleClick(int aiList, int aiIndex)
    if aiList == -1  ; sent again every few frames until the window is filled
        if !WindowReady
            DPLC:Plugin.NoteDiagnostic("Command window ready")
            WindowReadyNow()
        endif
        return 0
    elseif aiList == -2
        CloseWindow()
        return 2
    elseif aiList >= 10  ; a sector or marker picked on the map
        MapPick(aiList - 10, aiIndex)
    elseif aiList == 0 && WindowScreen == WINDOW_MAP
        if MapButton(aiIndex)
            if UI.IsMenuOpen(WINDOW_MENU)
                return 0  ; nothing to redraw (zoom)
            endif
            return 2
        endif
    elseif aiList == 0
        if WindowButton(aiIndex)
            return 2  ; closed
        endif
    else
        WindowRow(aiList, aiIndex)
    endif
    return 1
EndFunction

Var Function Rows(string[] asRows)
    if !asRows
        return Utility.VarArrayToVar(new Var[0])  ; a native that gave none
    endif
    Var[] v = new Var[asRows.Length]
    int k = 0
    while k < asRows.Length
        v[k] = asRows[k]
        k += 1
    endwhile
    return Utility.VarArrayToVar(v)
EndFunction

Function WindowShow(string asTitle, string asInfo, string asT1, string[] a1, int s1, string asT2, string[] a2, int s2, string asT3, string[] a3, int s3, string[] asButtons)
    Var[] args = new Var[12]
    args[0] = asTitle
    args[1] = asInfo
    args[2] = asT1
    args[3] = Rows(a1)
    args[4] = s1 as float
    args[5] = asT2
    args[6] = Rows(a2)
    args[7] = s2 as float
    args[8] = asT3
    args[9] = Rows(a3)
    args[10] = s3 as float
    args[11] = Rows(asButtons)
    UI.Invoke(WINDOW_MENU, "root1.Show", args)
EndFunction

Function WindowRender()
    ReadPlayerSpot()  ; targets nearest first
    if WindowScreen == WINDOW_BATTLES
        RenderBattles()
    elseif WindowScreen == WINDOW_MAP
        RenderMap()
    else
        RenderOrder()
    endif
EndFunction

string[] Function OrderKindNames()
    string[] k = new string[5]
    k[0] = "Assault"
    k[1] = "Raid"
    k[2] = "Liberate"
    k[3] = "Enemy post"
    k[4] = "Feint"
    return k
EndFunction

Function RenderOrder()
    RefreshOrderTargets()
    ; the names in one call each (seen in game 2026-11-14: a call per name made every
    ; click lag)
    string[] targets = new string[0]
    if OrderTargetIds && OrderTargetIds.Length > 0
        int mode = 0
        if OrderKind == ORDER_POST
            mode = 2
        elseif OrderOnNode()
            mode = 1
        endif
        targets = DPLC:Plugin.TargetNames(mode, OrderTargetIds)
    endif
    int[] planIds = DPLC:Plugin.OrderPlans(OrderKind)
    string[] plans = DPLC:Plugin.PlanNames(planIds)
    int pick = -1
    if targets.Length > 0
        pick = OrderIndex
    endif
    string[] b = new string[0]
    b.Add("Q|L2|Troops -5")
    b.Add("E|R2|Troops +5")
    b.Add("R|L3|All troops")
    b.Add("C|R3|Commander")
    b.Add("Enter|X|Send order")
    b.Add("X|Select|Clear marker")
    b.Add("B|Y|Battles")
    b.Add("M|Start|Map")
    b.Add("Tab|B|Close")
    string title = "C.H.A.S.E. Orders"
    WindowShow(title, OrderInfo(), "Order", OrderKindNames(), OrderKind, "Target", targets, pick, "Plan", plans, planIds.Find(OrderPlan), b)
EndFunction

string Function OrderInfo()
    string target = OrderTarget()
    string text = ""
    if target == ""
        if OrderKind == ORDER_LIBERATE
            text = "No settlement is occupied.\n"
        elseif OrderKind == ORDER_POST
            text = "No enemy post to attack.\n"
        else
            text = "No enemy sector to attack.\n"
        endif
    else
        text = OrderKindName(OrderKind) + ": " + OrderTargetName(target) + "\n"
    endif
    text += "\nPlan: " + DPLC:Plugin.PlanName(OrderPlan) + "\n" + DPLC:Plugin.PlanBlurb(OrderPlan) + "\n"
    if OrderPlan == PLAN_BARRAGE
        string guns = DPLC:Plugin.GunsLine(OrderKind, target)
        if guns == ""
            guns = "Guns: none until the Castle's guns are restored."
        endif
        text += guns + "\n"
    endif
    text += "\nTroops: " + (OrderTroopCount() as int) + " Minutemen\nReserve: " + (DPLC:Plugin.Manpower() as int) + "\n"
    text += "Commander: " + CommanderName() + "\n"
    if target != ""
        string problem = DPLC:Plugin.OrderProblem(OrderKind, target, OrderTroopCount(), 0.0, OrderPlan)
        float chance = DPLC:Plugin.ForecastOrder(OrderKind, target, OrderTroopCount(), 0.0, OrderPlan)
        if problem != ""
            text += "\nCANNOT SEND: " + problem
        elseif chance < 0.0
            text += "\nRefused: no troops, or it is already under way."
        else
            text += "\nWin chance: " + ((chance * 100.0) as int) + "%"
            if chance < LOW_CHANCE
                text += "\nLikely to fail."
            endif
            text += RaidHint(target)
        endif
    endif
    if WindowNote != ""
        text += "\n\n" + WindowNote
    endif
    return text
EndFunction

Function SetOrderKind(int aiKind)
    OrderKind = aiKind
    OrderTargetIds = DPLC:Plugin.OrderTargets(aiKind, TickX, TickY)
    OrderIndex = 0
    int[] plans = DPLC:Plugin.OrderPlans(aiKind)
    if plans.Length > 0 && plans.Find(OrderPlan) < 0
        OrderPlan = plans[0]  ; the old plan does not suit this kind of order
    endif
    MarkOrderTarget()
EndFunction

Function RenderBattles()
    int[] ids = DPLC:Plugin.BattleIds()
    string[] rows = new string[0]
    string listTitle = "Battle"
    string info = ""
    int pick = -1
    if ids.Length == 0
        listTitle = "On the march"
        int[] marches = DPLC:Plugin.MarchIds()
        int m = 0
        while m < marches.Length && m < 20
            rows.Add(DPLC:Plugin.MarchLine(marches[m]))
            m += 1
        endwhile
        info = "No battle under way."
        if marches.Length > 0
            info += "\nArmies on the march are listed. Each fights when it arrives; be there to lead it."
        endif
    else
        int battle = OrderBattle()
        pick = OrderBattleIndex
        int i = 0
        while i < ids.Length
            rows.Add("#" + ids[i] + " " + BattlePlaceName(ids[i]))
            i += 1
        endwhile
        info = BattlePlaceName(battle) + "\n" + DPLC:Plugin.BattleLine(battle) + "\n"
        string last = DPLC:Plugin.BattleNote(battle)
        if last != ""
            info += "\nLast hour: " + last + "\n"
        endif
        float relief = DPLC:Plugin.ReliefOnWay(battle)
        if relief >= 1.0
            info += "Enemy help on its way: " + (relief as int) + " men\n"
        endif
        info += "\nNew plan: " + DPLC:Plugin.PlanName(OrderBattlePlan) + "\n" + DPLC:Plugin.PlanBlurb(OrderBattlePlan) + "\n"
        info += "\nCommander: " + CommanderName() + "\nReserve: " + (DPLC:Plugin.Manpower() as int) + " Minutemen"
    endif
    if WindowNote != ""
        info += "\n\n" + WindowNote
    endif
    string[] plans = new string[0]
    int p = 0
    while p < PLAN_COUNT
        plans.Add(DPLC:Plugin.PlanName(p))
        p += 1
    endwhile
    string planTitle = ""
    if ids.Length > 0
        planTitle = "New plan"
    endif
    string[] b = new string[0]
    b.Add("Enter|X|Send plan")
    b.Add("E|R2|Reinforce +5")
    b.Add("C|R3|Commander")
    b.Add("R|Select|Retreat")
    b.Add("B|Y|Orders")
    b.Add("M|Start|Map")
    b.Add("Tab|B|Close")
    string[] empty = new string[0]
    string title = "C.H.A.S.E. Battles"
    WindowShow(title, info, listTitle, rows, pick, planTitle, plans, OrderBattlePlan, "", empty, -1, b)
EndFunction

string Function BattlePlaceName(int aiBattle)
    string place = DPLC:Plugin.BattlePlace(aiBattle)
    if place != ""
        return DPLC:Plugin.NodeName(place)
    endif
    return DPLC:Plugin.ZoneName(DPLC:Plugin.BattleZone(aiBattle))
EndFunction

Function WindowRow(int aiList, int aiIndex)
    WindowNote = ""
    if WindowScreen == WINDOW_BATTLES
        int[] ids = DPLC:Plugin.BattleIds()
        if aiList == 1 && aiIndex >= 0 && aiIndex < ids.Length
            OrderBattleIndex = aiIndex
            float[] info = DPLC:Plugin.BattlePlanInfo(ids[aiIndex])
            if info.Length >= 1
                OrderBattlePlan = info[0] as int  ; start from the plan it uses now
            endif
            MarkBattle(ids[aiIndex])
        elseif aiList == 2 && aiIndex >= 0 && aiIndex < PLAN_COUNT
            OrderBattlePlan = aiIndex
        endif
        return
    endif
    if aiList == 1 && aiIndex >= 0 && aiIndex <= ORDER_DIVERSION
        SetOrderKind(aiIndex)
    elseif aiList == 2 && OrderTargetIds && aiIndex >= 0 && aiIndex < OrderTargetIds.Length
        OrderIndex = aiIndex
        MarkOrderTarget()
    elseif aiList == 3
        int[] plans = DPLC:Plugin.OrderPlans(OrderKind)
        if aiIndex >= 0 && aiIndex < plans.Length
            OrderPlan = plans[aiIndex]
        endif
    endif
EndFunction

; True if the window closed.
bool Function WindowButton(int aiIndex)
    WindowNote = ""
    if WindowScreen == WINDOW_BATTLES
        int battle = OrderBattle()
        if aiIndex == 0
            WindowNote = SendBattlePlan(battle, OrderBattlePlan)
            WindowToast(WindowNote)
        elseif aiIndex == 1
            if battle > 0
                WindowNote = SendReinforcements(battle)
                WindowToast(WindowNote)
            endif
        elseif aiIndex == 2
            HoloNextCommander()
        elseif aiIndex == 3
            WindowNote = SendRetreat(battle)
            WindowToast(WindowNote)
        elseif aiIndex == 4
            WindowScreen = WINDOW_ORDER
        elseif aiIndex == 5
            WindowScreen = WINDOW_MAP
        else
            CloseWindow()
            return true
        endif
        return false
    endif
    if aiIndex == 0
        HoloStepTroops(-5)
    elseif aiIndex == 1
        HoloStepTroops(5)
    elseif aiIndex == 2
        OrderTroops = -2
    elseif aiIndex == 3
        HoloNextCommander()
    elseif aiIndex == 4
        WindowNote = WindowSend()
        WindowToast(WindowNote)  ; seen 2026-11-14: hard to tell whether it went
    elseif aiIndex == 5
        HoloClearMarker()
        WindowNote = "Target marker cleared."
    elseif aiIndex == 6
        WindowScreen = WINDOW_BATTLES
    elseif aiIndex == 7
        WindowScreen = WINDOW_MAP
    else
        CloseWindow()
        return true
    endif
    return false
EndFunction

; ---------------------------------------------------------------- war map (2026-11-14)
; The window's Map page: the Pip-Boy's own map with the ground coloured by who holds
; it (DPLC:Plugin.MapProvinces), the front, attacks pulsing, settlements, battles,
; armies and convoys on the roads with where they go, posts, and the player.
; Picking one shows its card (DPLC:Plugin.MapInfo) and, where there is one, the order
; to give there (MapAction): it opens the Orders page with that target, or the
; Battles page on that battle.
int MapSelLayer = -1
int MapSelIndex = -1
string MapActionKind = ""
string MapActionTarget = ""

Function RenderMap()
    float renderStart = Utility.GetCurrentRealTime()
    float sinceScan = renderStart - LastMarkerScan
    if sinceScan > 60.0 || sinceScan < 0.0
        ; our camps first, here (30 markers, quick): seen in game 2026-11-15, the first
        ; open of the map showed no You and What Army 2 camp until it was opened again
        ScanFootholds()
        ScanMapMarkers()  ; places found or lost since (a thread of its own, drawn again when done)
    endif
    string info = DPLC:Plugin.MapSummary()
    string sel = ""
    MapActionKind = ""
    MapActionTarget = ""
    if MapSelLayer >= 0
        string card = DPLC:Plugin.MapInfo(MapSelLayer, MapSelIndex)
        if card == ""
            MapSelLayer = -1  ; it is gone (the battle ended, the army arrived)
        else
            info = card
            sel = MapSelLayer + ":" + MapSelIndex
            string[] acts = DPLC:Plugin.MapAction(MapSelLayer, MapSelIndex)
            if acts.Length >= 2
                MapActionKind = acts[0]
                MapActionTarget = acts[1]
            endif
        endif
    endif
    if WindowNote != ""
        info += "\n\n" + WindowNote
    endif
    string[] b = new string[0]
    b.Add("Q|L2|Zoom out")
    b.Add("E|R2|Zoom in")
    b.Add("C|R3|Centre on me")
    string act = MapActionLabel()
    if act != ""
        b.Add("Enter|X|" + act)
    endif
    b.Add("O|Y|Orders")
    b.Add("B|Select|Battles")
    b.Add("Tab|B|Close")
    Var[] args = new Var[15]
    args[0] = "C.H.A.S.E. War Map"
    args[1] = info
    args[2] = Rows(DPLC:Plugin.MapData(0))
    args[3] = Rows(DPLC:Plugin.MapData(1))
    args[4] = Rows(DPLC:Plugin.MapData(2))
    args[5] = Rows(DPLC:Plugin.MapData(3))
    args[6] = Rows(DPLC:Plugin.MapData(4))
    args[7] = Rows(b)
    args[8] = TickX
    args[9] = TickY
    args[10] = sel
    string[] provinces = DPLC:Plugin.MapProvinces()
    args[11] = Rows(provinces)
    args[12] = Rows(DPLC:Plugin.MapSites())  ; the game's places, with their Pip-Boy icons
    args[13] = Rows(DPLC:Plugin.MapLines())  ; march arrows, watch rings
    args[14] = Rows(DPLC:Plugin.MapDanger())  ; how dangerous each cell is: every road on the map coloured by it
    float gathered = Utility.GetCurrentRealTime() - renderStart
    UI.Invoke(WINDOW_MENU, "root1.ShowMap", args)
    ; where the time goes (seen 2026-11-15: slow to open, stutters): logged when slow
    int showMs = UI.Get(WINDOW_MENU, "root1.mapShowMs") as int
    int lightMs = UI.Get(WINDOW_MENU, "root1.mapLightMs") as int
    if gathered >= 0.2 || showMs >= 200 || lightMs >= 40
        DPLC:Plugin.NoteDiagnostic("War map timing: Papyrus " + ((gathered * 1000.0) as int) + " ms, window " + showMs + " ms (markers " + (UI.Get(WINDOW_MENU, "root1.mapMarksMs") as int) + ", full drawing " + (UI.Get(WINDOW_MENU, "root1.mapRedrawMs") as int) + "), slowest drawing while dragged " + lightMs + " ms")
    endif
    ; how the page drew (numbers: seen in game 2026-11-14, strings made at run time in
    ; the window read back as None)
    int drawn = UI.Get(WINDOW_MENU, "root1.mapState") as int
    int coloured = UI.Get(WINDOW_MENU, "root1.mapRegions") as int
    string source = "state " + drawn + " (picture " + (UI.Get(WINDOW_MENU, "root1.mapPicW") as int) + " wide from path " + (UI.Get(WINDOW_MENU, "root1.mapTry") as int) + ", " + (UI.Get(WINDOW_MENU, "root1.mapBad") as int) + " bad points), provinces " + provinces.Length + " lines, " + coloured + " coloured (" + (UI.Get(WINDOW_MENU, "root1.mapParseMs") as int) + " ms; places " + (UI.Get(WINDOW_MENU, "root1.mapStatPlaces") as int) + ", outlines " + (UI.Get(WINDOW_MENU, "root1.mapStatRings") as int) + ", holes " + (UI.Get(WINDOW_MENU, "root1.mapStatHoles") as int) + ", tiny " + (UI.Get(WINDOW_MENU, "root1.mapStatTiny") as int) + ", strips " + (UI.Get(WINDOW_MENU, "root1.mapStrips") as int) + ", first outline " + (UI.Get(WINDOW_MENU, "root1.mapDiagLen") as int) + " numbers area " + (UI.Get(WINDOW_MENU, "root1.mapDiagArea") as int) + " box " + (UI.Get(WINDOW_MENU, "root1.mapDiagW") as int) + "x" + (UI.Get(WINDOW_MENU, "root1.mapDiagH") as int) + " at " + (UI.Get(WINDOW_MENU, "root1.mapDiagX") as int) + "," + (UI.Get(WINDOW_MENU, "root1.mapDiagY") as int) + " (tenths), chains " + (UI.Get(WINDOW_MENU, "root1.mapStatChains") as int) + "), " + (UI.Get(WINDOW_MENU, "root1.mapStatSites") as int) + " places shown, markers " + (UI.Get(WINDOW_MENU, "root1.iconSource") as string)
    if source != MapLoggedSource
        MapLoggedSource = source
        DPLC:Plugin.NoteDiagnostic("War map: " + source)
    endif
EndFunction

string MapLoggedSource = ""

string Function MapActionLabel()
    if MapActionKind == "assault"
        return "Attack here"
    elseif MapActionKind == "hold"
        return "Send men to hold it"
    elseif MapActionKind == "liberate"
        return "Liberate"
    elseif MapActionKind == "post"
        return "Take the post"
    elseif MapActionKind == "battle"
        return "Open the battle"
    elseif MapActionKind == "breakout"
        return "Break out"
    endif
    return ""
EndFunction

Function MapPick(int aiLayer, int aiIndex)
    WindowNote = ""
    if aiLayer == MapSelLayer && aiIndex == MapSelIndex
        MapSelLayer = -1  ; picked again: let go
        return
    endif
    MapSelLayer = aiLayer
    MapSelIndex = aiIndex
EndFunction

; True when nothing is to be redrawn (closed, or only the view changed).
bool Function MapButton(int aiIndex)
    WindowNote = ""
    int shift = 0
    if MapActionLabel() != ""
        shift = 1
    endif
    if aiIndex == 0 || aiIndex == 1
        Var[] z = new Var[1]
        z[0] = (aiIndex * 2 - 1) as float  ; -1 out, +1 in
        UI.Invoke(WINDOW_MENU, "root1.MapZoom", z)
        return true
    elseif aiIndex == 2
        UI.Invoke(WINDOW_MENU, "root1.MapCentre")
        return true
    elseif shift == 1 && aiIndex == 3
        MapOrder()
    elseif aiIndex == 3 + shift
        WindowScreen = WINDOW_ORDER
    elseif aiIndex == 4 + shift
        WindowScreen = WINDOW_BATTLES
    else
        CloseWindow()
        return true
    endif
    return false
EndFunction

; The order picked on the map: the Orders page set on it, or the battle opened.
Function MapOrder()
    if MapActionKind == "breakout"  ; our men cut off: the General's call
        if DPLC:Plugin.BreakOut(MapActionTarget)
            WindowNote = "The men are breaking out. About half will make it home."
            MapSelLayer = -1
        else
            WindowNote = "They cannot break out now: a fight is on there."
        endif
        return
    endif
    if MapActionKind == "battle"
        int[] ids = DPLC:Plugin.BattleIds()
        int i = ids.Find(MapActionTarget as int)
        if i >= 0
            OrderBattleIndex = i
            float[] info = DPLC:Plugin.BattlePlanInfo(ids[i])
            if info.Length >= 1
                OrderBattlePlan = info[0] as int
            endif
            MarkBattle(ids[i])
        endif
        WindowScreen = WINDOW_BATTLES
        return
    endif
    int kind = ORDER_ASSAULT
    if MapActionKind == "liberate"
        kind = ORDER_LIBERATE
    elseif MapActionKind == "post"
        kind = ORDER_POST
    endif
    SetOrderKind(kind)
    int t = OrderTargetIds.Find(MapActionTarget)
    if t >= 0
        OrderIndex = t
        MarkOrderTarget()
    endif
    if MapActionKind == "hold"
        WindowNote = "Nobody holds it: the men walk in without a fight."
    endif
    WindowScreen = WINDOW_ORDER
EndFunction

; HoloSend without its message boxes (the window shows the answer).
string Function WindowSend()
    string target = OrderTarget()
    if target == ""
        return "No target."
    endif
    float troops = OrderTroopCount()
    string problem = DPLC:Plugin.OrderProblem(OrderKind, target, troops, 0.0, OrderPlan)
    if problem != ""
        return "Cannot send: " + problem
    endif
    if DPLC:Plugin.ForecastOrder(OrderKind, target, troops, 0.0, OrderPlan) < 0.0
        return "Refused: no troops to send, or it is already under way."
    endif
    int id = DPLC:Plugin.StartMarch(OrderKind, target, troops, 0.0, OrderPlan)
    if id == -999999
        return OrderTargetName(target) + ": nobody holds it. " + (troops as int) + " Minutemen take it without a fight."
    elseif id == 0
        return "Order refused."
    endif
    MarkOrderTarget()
    RefreshOrderObjective()
    if id > 0
        float hours = DPLC:Plugin.MarchHoursLeft(id)
        string dark = ""
        if OrderPlan == PLAN_NIGHT && !IsNight(hours)
            dark = " They lie low there until dark (20:00)."
        endif
        return "SENT: army #" + id + " (" + (troops as int) + " Minutemen) marches on " + OrderTargetName(target) + ". Arrives in about " + (Math.Ceiling(hours) as int) + " h." + dark + " Be there to lead it."
    endif
    return "SENT: battle #" + (-id) + " under way at " + OrderTargetName(target) + " (" + DPLC:Plugin.PlanName(DPLC:Plugin.EffectiveOrderPlan(OrderKind, target, OrderPlan)) + ")."
EndFunction

; ---------------------------------------------------------------- one-page orders (CK part J)
; One Order page
; and one Battle page where every button shows the whole page again, with back and
; forward on targets, plans and battles, the field commander on the page, troops by
; 5, and a garrison menu that sets any number. Page 5 = Order, page 6 = Battle,
; main menu item 6 = Garrisons.
int CommanderNow = 0  ; 0 none, 1 Preston Garvey, 2 Ronnie Shaw (DPLC:Plugin.SetFieldCommander)

Function HoloOrderPage(int aiItem)
    if aiItem >= 1 && aiItem <= 3
        HoloSetKind(aiItem - 1)
        return
    elseif aiItem == 4
        HoloSetKind(ORDER_POST)
        return
    elseif aiItem == 5
        HoloSetKind(ORDER_DIVERSION)
        return
    elseif aiItem == 6 || aiItem == 7
        HoloStepTarget(aiItem * 2 - 13)  ; 6 -> -1, 7 -> +1
        return
    elseif aiItem == 8 || aiItem == 9
        HoloStepPlan(aiItem * 2 - 17)  ; 8 -> -1, 9 -> +1
        return
    elseif aiItem == 10
        HoloNextCommander()
    elseif aiItem == 11
        HoloStepTroops(-5)
    elseif aiItem == 12
        HoloStepTroops(5)
    elseif aiItem == 13
        OrderTroops = -2
    elseif aiItem == 14
        HoloSend()
        return
    elseif aiItem == 16
        HoloClearMarker()
        Debug.MessageBox("C.H.A.S.E.: target marker cleared.")
        return
    endif
    ShowOrder()
EndFunction

Function HoloBattlePage(int aiItem)
    if aiItem == 1 || aiItem == 2
        HoloStepBattle(aiItem * 2 - 3)  ; 1 -> -1, 2 -> +1
        return
    endif
    int battle = OrderBattle()
    if battle <= 0
        OrderBattleIndex = -1
        ShowMarches()
        return
    endif
    string note = ""
    if aiItem == 3 || aiItem == 4
        int[] anyPlan  ; None: every plan
        OrderBattlePlan = StepInList(anyPlan, OrderBattlePlan, aiItem * 2 - 7, PLAN_COUNT)
    elseif aiItem == 5
        note = SendBattlePlan(battle, OrderBattlePlan)
    elseif aiItem == 6
        note = SendReinforcements(battle)
    elseif aiItem == 7
        HoloNextCommander()
    elseif aiItem == 8
        note = SendRetreat(battle)
    endif
    ShowBattle(battle, note)
EndFunction

; Moves aiValue aiStep places in aiList (wrapping); an empty list means 0..aiCount-1.
int Function StepInList(int[] aiList, int aiValue, int aiStep, int aiCount)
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

; The target list is read again every time (a sector may have changed hands since);
; the current target stays picked if it is still there.
Function RefreshOrderTargets()
    string keep = OrderTarget()
    Actor player = Me()
    OrderTargetIds = DPLC:Plugin.OrderTargets(OrderKind, TickX, TickY)
    OrderIndex = 0
    if keep != "" && OrderTargetIds
        int i = OrderTargetIds.Find(keep)
        if i >= 0
            OrderIndex = i
        endif
    endif
EndFunction

Function HoloStepTarget(int aiStep)
    RefreshOrderTargets()
    if OrderTargetIds && OrderTargetIds.Length > 0
        OrderIndex = (OrderIndex + aiStep) % OrderTargetIds.Length
        if OrderIndex < 0
            OrderIndex += OrderTargetIds.Length
        endif
    endif
    MarkOrderTarget()
    ShowOrder()
EndFunction

Function HoloStepPlan(int aiStep)
    OrderPlan = StepInList(DPLC:Plugin.OrderPlans(OrderKind), OrderPlan, aiStep, PLAN_COUNT)
    ShowOrder()
EndFunction

Function HoloStepTroops(int aiDelta)
    float pool = DPLC:Plugin.Manpower()
    int n = (OrderTroopCount() as int) + aiDelta
    if n < 0
        n = 0
    elseif n > (pool as int)
        n = pool as int
    endif
    OrderTroops = n
EndFunction

Function HoloNextCommander()
    CommanderNow = (CommanderNow + 1) % 3
    DPLC:Plugin.SetFieldCommander(CommanderNow)
EndFunction

string Function CommanderName()
    if CommanderNow == 1
        return "Preston Garvey"
    elseif CommanderNow == 2
        return "Ronnie Shaw"
    endif
    return "none"
EndFunction

Function HoloStepBattle(int aiStep)
    int[] ids = DPLC:Plugin.BattleIds()
    if ids.Length == 0
        OrderBattleIndex = -1
        ShowMarches()
        return
    endif
    if OrderBattleIndex < 0 || OrderBattleIndex >= ids.Length
        OrderBattleIndex = 0
    else
        OrderBattleIndex = (OrderBattleIndex + aiStep) % ids.Length
        if OrderBattleIndex < 0
            OrderBattleIndex += ids.Length
        endif
    endif
    int battle = ids[OrderBattleIndex]
    float[] info = DPLC:Plugin.BattlePlanInfo(battle)
    if info.Length >= 1
        OrderBattlePlan = info[0] as int  ; start from the plan it uses now
    endif
    MarkBattle(battle)
    ShowBattle(battle, "")
EndFunction

Function MarkBattle(int aiBattle)
    string place = DPLC:Plugin.BattlePlace(aiBattle)
    Location loc = NodeLocation(place)
    if !loc
        loc = ZoneNameLocation(DPLC:Plugin.BattleZone(aiBattle))
    endif
    ObjectReference ref = NodeRef(place)
    if !ref
        ref = PlaceOrderMarker(DPLC:Plugin.BattlePosition(aiBattle))
    endif
    ShowMarker(ref, loc)
    RefreshOrderObjective()
EndFunction

; Garrisons: one message box that stays open (CK part J, DPLC_GarrisonMenu): the
; place, how many stand there and the reserve; -10 / -1 / +1 / +10 / All / None move
; soldiers at once, Next place, Done.
Message Property DPLC_GarrisonMenu Auto
int GarrisonIndex = 0

Function HoloGarrisons()
    if !DPLC_GarrisonMenu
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
        if GarrisonIndex >= places.Length
            GarrisonIndex = 0
        endif
        string id = places[GarrisonIndex]
        bool sector = GarrisonIndex < DPLC:Plugin.GarrisonSectorCount()
        int zone = -1
        Location loc = None
        float stationed = 0.0
        if sector
            zone = DPLC:Plugin.FindZone(id)
            loc = ZoneNameLocation(zone)
            stationed = DPLC:Plugin.ZoneGarrison(zone)
        else
            loc = NodeLocation(id)
            stationed = DPLC:Plugin.SettlementGarrison(id)
        endif
        LocationAlias where = GetAlias(ORDER_LOCATION_ALIAS) as LocationAlias
        if where && loc
            where.ForceLocationTo(loc)
        endif
        DPLC:Plugin.SetAliasText(self, ORDER_LOCATION_ALIAS, loc)
        int pick = DPLC_GarrisonMenu.Show(stationed, DPLC:Plugin.Manpower())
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
            GarrisonIndex = (GarrisonIndex + 1) % places.Length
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

; ---------------------------------------------------------------- Command page (CK part K)
; The General delegates and runs spies. Page 7:
; 1 morning report, 2 named soldiers, 3 army and arsenal, 4 front commander stance,
; 5 automatic garrisons on/off, 6 spy mission (next kind), 7 spy target (next),
; 8 send the agent.
int SpyMissionNow = 0
string[] SpyTargets
int SpyTargetIndex = 0

Function HoloCommandPage(int aiItem)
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
        SpyMissionNow = (SpyMissionNow + 1) % 6
        RefreshSpyTargets()
        ShowSpyOrder("")
    elseif aiItem == 7
        RefreshSpyTargets()
        if SpyTargets && SpyTargets.Length > 0
            SpyTargetIndex = (SpyTargetIndex + 1) % SpyTargets.Length
        endif
        ShowSpyOrder("")
    elseif aiItem == 8
        string target = SpyTarget()
        if SpyMissionNow != 5 && target == ""
            ShowSpyOrder("No target for this mission.")
            return
        endif
        int agent = DPLC:Plugin.SendSpy(SpyMissionNow, target)
        if agent > 0
            ShowSpyOrder("The agent is on the way. Report in about a day.")
        else
            ShowSpyOrder("Refused: no free agent, or not a valid target.")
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

; ---------------------------------------------------------------- quartermaster
; The General does not haul crates. Every tick; the plugin
; names the settlements whose run to the arsenal is due (about every two days). Each
; packs the food, water and aid in its workbench above the share kept at home and
; sends it with a small escort; the run can be ambushed like any convoy.
Function CheckSupplyRuns()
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
        int id = SendSupplyRun(origins[i], arsenal, info[0], info[1])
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

int SUPPLY_SCAN_MAX = 200 Const
int SUPPLY_KINDS_MAX = 40 Const

; Packs and dispatches one run. The convoy id, or <= 0 (the items go back).
int Function SendSupplyRun(string asOrigin, string asArsenal, float afEscort, float afKeep)
    ObjectReference bench = NodeRef(asOrigin)
    if !bench
        return 0
    endif
    Form[] stock = bench.GetInventoryItems()
    Form[] items = new Form[0]
    int[] counts = new int[0]
    int i = 0
    ; Measured 2026-11-12: 2.9 s on a big SS2 workbench (two frame waits per item).
    while i < stock.Length && i < SUPPLY_SCAN_MAX && items.Length < SUPPLY_KINDS_MAX
        Potion aid = stock[i] as Potion  ; food, drink and chems; never weapons, armor or ammo
        if aid
            int have = bench.GetItemCount(aid)
            int take = have - Math.Ceiling(have * afKeep)
            if take > 0
                bench.RemoveItem(aid, take, true)
                items.Add(aid)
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
    float power = DPLC:Plugin.EscortPower(troops, 0.0, 0.0, 0.0, Me().GetLevel(), bonus, 0.0)
    float morale = DPLC:Plugin.EscortMorale(troops, 0.0, 0.0, 0.0, bonus, 0.0)
    int brahmin = 1
    int id = DPLC:Plugin.Dispatch("Supply run", asOrigin, asArsenal, 0, brahmin, power, items, counts, troops, 0.0, morale)
    while id == -4 && brahmin < 4  ; over capacity: another pack animal
        brahmin += 1
        id = DPLC:Plugin.Dispatch("Supply run", asOrigin, asArsenal, 0, brahmin, power, items, counts, troops, 0.0, morale)
    endwhile
    if id <= 0
        GiveToNode(asOrigin, items, counts)
    endif
    return id
EndFunction

Function RefreshSpyTargets()
    Actor player = Me()
    if SpyMissionNow == 2  ; agitation: occupied settlements
        SpyTargets = DPLC:Plugin.OrderTargets(ORDER_LIBERATE, TickX, TickY)
    elseif SpyMissionNow == 5
        SpyTargets = new string[0]
    else
        SpyTargets = DPLC:Plugin.OrderTargets(ORDER_ASSAULT, TickX, TickY)
    endif
    if !SpyTargets || SpyTargetIndex >= SpyTargets.Length
        SpyTargetIndex = 0
    endif
EndFunction

string Function SpyTarget()
    if SpyMissionNow == 5 || !SpyTargets || SpyTargetIndex >= SpyTargets.Length
        return ""
    endif
    return SpyTargets[SpyTargetIndex]
EndFunction

Function ShowSpyOrder(string asNote)
    string target = SpyTarget()
    string text = "SPY MISSION: " + DPLC:Plugin.SpyMissionName(SpyMissionNow) + "\n"
    if SpyMissionNow == 5
        text += "Target: their spies among our settlers\n"
    elseif target == ""
        text += "Target: none\n"
    elseif SpyMissionNow == 2
        text += "Target: " + DPLC:Plugin.NodeName(target) + "\n"
    else
        text += "Target: " + DPLC:Plugin.ZoneName(DPLC:Plugin.FindZone(target)) + "\n"
    endif
    float chance = DPLC:Plugin.SpyChanceNow(SpyMissionNow)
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

; ---------------------------------------------------------------- rear camps (3D)
; A big front has a real rear. Near a crossroads in a
; frontline sector we hold, a camp (tents, flag, sandbags, two Minutemen); near one
; in an organized enemy sector next to our ground (Gunners), their camp with guards
; (a target). Up to one camp at a time, near the player; deleted when he is far.
float CAMP_SHOW = 3500.0 Const
float CAMP_HIDE = 6000.0 Const
string CampNode = ""
ObjectReference CampAnchor
ObjectReference[] CampPieces
Actor[] CampMen

Function CheckRearCamps()
    Actor player = Me()
    bool outdoors = TickOutdoors
    if CampNode != ""
        if !outdoors || !CampAnchor || PlayerDist(CampX, CampY) > CAMP_HIDE
            HideCamp()
        endif
        return
    endif
    if !outdoors || Battle3DId != 0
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
            if at.Length >= 3 && PlayerDist(at[0], at[1]) <= CAMP_SHOW
                ShowCamp(sites[i], at, enemy)
                return
            endif
        endif
        i += 1
    endwhile
EndFunction

float CampX = 0.0
float CampY = 0.0

Function ShowCamp(string asNode, float[] afAt, bool abEnemy)
    DPLC:Plugin.NoteDiagnostic("Rear camp placing at " + asNode)
    CampAnchor = SetMarker(CampAnchor)
    if !CampAnchor
        return
    endif
    ; a little off the crossroads, to the side of the road
    CampX = afAt[0] + 700.0
    CampY = afAt[1] + 300.0
    CampAnchor.SetPosition(CampX, CampY, afAt[2])
    CampAnchor.MoveToNearestNavmeshLocation()
    CampNode = asNode
    CampPieces = new ObjectReference[0]
    CampMen = new Actor[0]
    PlaceCampAt(0x00064130, 0.0, 0.0, 90.0)       ; tent (checkpoint "Bunker")
    PlaceCampAt(0x00064130, 450.0, 0.0, 90.0)
    PlaceCampAt(0x00072A0C, 0.0, -350.0, 0.0)     ; sandbags
    PlaceCampAt(0x00072A0C, 450.0, -350.0, 0.0)
    if abEnemy
        PlaceCampAt(0x00001E02, 220.0, 380.0, 0.0)  ; a barricade, no Minutemen flag
        Actor[] guards = SpawnGroup(CampAnchor, "gunners", 2, 360.0, 150.0, 500.0, None, 2)
        AddAll(CampMen, guards)
    else
        PlaceCampAt(0x0016BD74, 220.0, 380.0, 0.0)  ; our flag
        ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
        int k = 0
        while soldier && k < 2
            Actor man = CampAnchor.PlaceActorAtMe(soldier)
            if man
                man.MoveTo(CampAnchor, Utility.RandomFloat(-300.0, 300.0), Utility.RandomFloat(-300.0, 300.0), 0.0)
                man.MoveToNearestNavmeshLocation()
                CampMen.Add(man)
            endif
            k += 1
        endwhile
    endif
    DPLC:Plugin.NoteDiagnostic("Rear camp shown at " + asNode + ", enemy " + abEnemy)
EndFunction

Function PlaceCampAt(int aiForm, float afX, float afY, float afRot)
    Form base = Game.GetFormFromFile(aiForm, "Fallout4.esm")
    if !base || !CampAnchor
        return
    endif
    ObjectReference piece = CampAnchor.PlaceAtMe(base)
    if piece
        piece.MoveTo(CampAnchor, afX, afY, 0.0)
        piece.MoveToNearestNavmeshLocation()  ; on the ground, never on water
        piece.SetAngle(0.0, 0.0, afRot)
        CampPieces.Add(piece)
    endif
EndFunction

Function HideCamp()
    int k = 0
    while CampPieces && k < CampPieces.Length
        if CampPieces[k]
            CampPieces[k].Disable()
            CampPieces[k].Delete()
        endif
        k += 1
    endwhile
    k = 0
    while CampMen && k < CampMen.Length
        KeepOrDelete(CampMen[k], true)
        k += 1
    endwhile
    CampPieces = new ObjectReference[0]
    CampMen = new Actor[0]
    CampNode = ""
EndFunction

; ---------------------------------------------------------------- sites in 3D (2026-11-12)
; Every place has a role (data/DPLC/sites.json) and
; develops while its ground is held. Near a developed site, outdoors, its look goes up:
; the hand-made layout (sites.json "pieces") if there is one, else one by role and
; stage from vanilla pieces, with people (settlers, soldiers, or the enemy's guards).
; One site at a time near the player, all deleted when he leaves or the site changes.
float PLACE_SHOW = 3500.0 Const
float PLACE_HIDE = 6000.0 Const
int PLACE_MEN_MAX = 8 Const
string PlaceShown = ""
int PlaceStageShown = 0
int PlaceOwnerShown = 0
ObjectReference PlaceAnchor
ObjectReference[] PlacePieces
Actor[] PlaceMen
int ROLE_TOWN = 1 Const
int ROLE_BASE = 2 Const
int ROLE_HOSPITAL = 3 Const
int ROLE_FACTORY = 4 Const
int ROLE_FOUNDRY = 5 Const
int ROLE_DEPOT = 6 Const
int ROLE_WATCH = 7 Const

Function CheckPlaces()
    Actor player = Me()
    bool outdoors = TickOutdoors
    if PlaceShown != ""
        float[] info = DPLC:Plugin.SiteInfo(PlaceShown)
        bool gone = !outdoors || info.Length < 6 || PlayerDist(info[0], info[1]) > PLACE_HIDE
        if gone || (info[4] as int) != PlaceStageShown || (info[5] as int) != PlaceOwnerShown
            HidePlace()
        endif
        return
    endif
    if !outdoors || Battle3DId != 0
        return
    endif
    string[] near = DPLC:Plugin.SitesNear(TickX, TickY, PLACE_SHOW)
    int i = 0
    while i < near.Length
        float[] info = DPLC:Plugin.SiteInfo(near[i])
        if info.Length >= 6 && info[3] >= 1.0 && info[4] >= 1.0 && info[5] >= 1.0
            ShowPlace(near[i], info)
            return
        endif
        i += 1
    endwhile
EndFunction

Function ShowPlace(string asSite, float[] afInfo)
    PlaceAnchor = SetMarker(PlaceAnchor)
    if !PlaceAnchor
        return
    endif
    PlaceAnchor.SetPosition(afInfo[0], afInfo[1], afInfo[2])
    PlaceAnchor.MoveToNearestNavmeshLocation()
    PlaceShown = asSite
    PlaceStageShown = afInfo[4] as int
    PlaceOwnerShown = afInfo[5] as int
    PlacePieces = new ObjectReference[0]
    PlaceMen = new Actor[0]
    int role = afInfo[3] as int
    int stage = PlaceStageShown
    bool ours = PlaceOwnerShown == 1
    float[] own = DPLC:Plugin.SitePieces(asSite)
    if own.Length >= 4
        int k = 0
        while k + 3 < own.Length
            PlacePiece(own[k] as int, own[k + 1], own[k + 2], own[k + 3])
            k += 4
        endwhile
    elseif ours
        LayOutOurs(role, stage)
    else
        LayOutTheirs(DPLC:Plugin.SiteOwner(asSite), stage)
    endif
    if ours
        PeopleOurs(role, stage)
    else
        Actor[] guards = SpawnGroup(PlaceAnchor, DPLC:Plugin.SiteOwner(asSite), Min(stage * 2, PLACE_MEN_MAX), 360.0, 300.0, 900.0, None, 2)
        AddAll(PlaceMen, guards)
    endif
    DPLC:Plugin.NoteDiagnostic("Site shown: " + asSite + ", role " + role + ", stage " + stage + ", ours " + ours + ", " + PlacePieces.Length + " pieces, " + PlaceMen.Length + " people")
EndFunction

int Function Min(int a, int b)
    if a < b
        return a
    endif
    return b
EndFunction

; A ring of n pieces of one form around the anchor, from afFrom degrees.
Function PlaceRing(int aiForm, int aiCount, float afDist, float afFrom)
    int k = 0
    while k < aiCount
        float angle = afFrom + k * (360.0 / aiCount)
        PlacePiece(aiForm, afDist * Math.Sin(angle), afDist * Math.Cos(angle), angle)
        k += 1
    endwhile
EndFunction

; Vanilla pieces only (Fallout4.esm statics), more with each stage.
Function LayOutOurs(int aiRole, int aiStage)
    PlacePiece(0x0016BD74, 0.0, 300.0, 0.0)  ; our flag
    if aiRole == ROLE_TOWN
        PlacePiece(0x00060D53, 0.0, 0.0, 0.0)    ; campfire
        PlacePiece(0x001DA027, 0.0, 0.0, 0.0)    ; its fire
        PlaceRing(0x00064130, aiStage + 1, 650.0, 30.0)  ; tents
        if aiStage >= 2
            PlaceRing(0x002039EC, aiStage, 900.0, 0.0)   ; more shelters
        endif
    elseif aiRole == ROLE_BASE
        PlaceRing(0x00064130, aiStage * 2, 700.0, 0.0)   ; rows of tents
        PlaceRing(0x00072A0C, 2 + aiStage, 1000.0, 45.0)  ; sandbag walls
        PlaceRing(0x0008665B, aiStage, 450.0, 90.0)      ; cots
    elseif aiRole == ROLE_HOSPITAL
        PlaceRing(0x00064130, aiStage, 600.0, 0.0)
        PlaceRing(0x0008665B, aiStage * 2, 350.0, 15.0)  ; cots for the wounded
    elseif aiRole == ROLE_FOUNDRY
        PlaceRing(0x001DA026, aiStage, 500.0, 0.0)       ; fires and smoke
        PlaceRing(0x002039FD, aiStage, 800.0, 60.0)      ; work tents
    elseif aiRole == ROLE_FACTORY || aiRole == ROLE_DEPOT
        PlaceRing(0x00203A0B, aiStage, 600.0, 0.0)       ; covered stores
        PlaceRing(0x00072A0C, aiStage, 900.0, 30.0)
    elseif aiRole == ROLE_WATCH
        PlaceRing(0x00072A0C, 3 + aiStage, 400.0, 0.0)   ; a sandbag ring
    endif
EndFunction

Function LayOutTheirs(string asFaction, int aiStage)
    PlaceRing(0x00001E02, 2 + aiStage, 800.0, 0.0)  ; barricades
    if asFaction == "raiders" || asFaction == "forged"
        PlaceRing(0x002039EC, aiStage + 1, 550.0, 20.0)  ; raider shelters
    else
        PlaceRing(0x00064130, aiStage + 1, 550.0, 20.0)
    endif
EndFunction

Function PeopleOurs(int aiRole, int aiStage)
    int soldiers = 1
    int settlers = 0
    if aiRole == ROLE_TOWN
        settlers = aiStage * 2
    elseif aiRole == ROLE_BASE
        soldiers = aiStage * 3
    elseif aiRole == ROLE_HOSPITAL
        settlers = aiStage
    elseif aiRole == ROLE_FACTORY || aiRole == ROLE_FOUNDRY || aiRole == ROLE_DEPOT
        settlers = aiStage * 2
    elseif aiRole == ROLE_WATCH
        soldiers = aiStage
    endif
    soldiers = Min(soldiers, PLACE_MEN_MAX)
    settlers = Min(settlers, PLACE_MEN_MAX - soldiers)
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    int k = 0
    while soldier && k < soldiers
        PlacePerson(soldier)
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
            PlacePerson(who)
        endif
        k += 1
    endwhile
EndFunction

Function PlacePerson(ActorBase akBase)
    Actor a = PlaceAnchor.PlaceActorAtMe(akBase)
    if a
        a.MoveTo(PlaceAnchor, Utility.RandomFloat(-600.0, 600.0), Utility.RandomFloat(-600.0, 600.0), 0.0)
        a.MoveToNearestNavmeshLocation()
        PlaceMen.Add(a)
    endif
EndFunction

Function PlacePiece(int aiForm, float afX, float afY, float afRot)
    Form base = Game.GetFormFromFile(aiForm, "Fallout4.esm")
    if !base || !PlaceAnchor
        return
    endif
    ObjectReference piece = PlaceAnchor.PlaceAtMe(base)
    if piece
        piece.MoveTo(PlaceAnchor, afX, afY, 0.0)
        piece.MoveToNearestNavmeshLocation()  ; on the ground, never on water
        piece.SetAngle(0.0, 0.0, afRot)
        PlacePieces.Add(piece)
    endif
EndFunction

Function HidePlace()
    int k = 0
    while PlacePieces && k < PlacePieces.Length
        if PlacePieces[k]
            PlacePieces[k].Disable()
            PlacePieces[k].Delete()
        endif
        k += 1
    endwhile
    k = 0
    while PlaceMen && k < PlaceMen.Length
        KeepOrDelete(PlaceMen[k], true)
        k += 1
    endwhile
    PlacePieces = new ObjectReference[0]
    PlaceMen = new Actor[0]
    PlaceShown = ""
EndFunction

; ---------------------------------------------------------------- disguised agent (3D)
; Our agent wears their colours. While a mission runs in
; an enemy sector and the player comes near its lair, one of them stands there who
; is ours: their model, never hostile to the player (aggression 0), wearing a vanilla
; Minuteman hat as the sign. A marker on him would need a quest alias (later).
int AGENT_SIGN = 0x000E517D Const  ; ClothesMinutemanHat (Fallout4.esm)
string AgentZone = ""
Actor AgentActor

Function CheckDisguisedAgent()
    Actor player = Me()
    if AgentActor
        if AgentActor.IsDead() || player.GetDistance(AgentActor) > CAMP_HIDE || DPLC:Plugin.SpyZonesNow().Find(AgentZone) < 0
            KeepOrDelete(AgentActor, true)
            AgentActor = None
            AgentZone = ""
        endif
        return
    endif
    string[] zones = DPLC:Plugin.SpyZonesNow()
    int i = 0
    while i < zones.Length
        int zone = DPLC:Plugin.FindZone(zones[i])
        float[] at = ZoneTargetPoint(zone)
        if at.Length >= 3 && PlayerDist(at[0], at[1]) <= CAMP_SHOW
            DistantCursor = SetMarker(DistantCursor)
            if DistantCursor
                DistantCursor.SetPosition(at[0], at[1], at[2])
                DistantCursor.MoveToNearestNavmeshLocation()
                Actor[] one = SpawnGroup(DistantCursor, DPLC:Plugin.ZoneFaction(zone), 1, 360.0, 200.0, 600.0, None, 3)
                if one.Length > 0
                    AgentActor = one[0]
                    AgentActor.SetValue(Game.GetAggressionAV(), 0.0)
                    ; The sign is a vanilla item, the
                    ; Minuteman hat, on top of their uniform (kept on, not dropped).
                    Armor sign = Game.GetFormFromFile(AGENT_SIGN, "Fallout4.esm") as Armor
                    if sign
                        AgentActor.AddItem(sign, 1, true)
                        AgentActor.EquipItem(sign, true, true)
                    endif
                    AgentZone = zones[i]
                    Debug.Notification("Our agent is there, in their colours and a Minuteman hat.")
                endif
            endif
            return
        endif
        i += 1
    endwhile
EndFunction

; ---------------------------------------------------------------- settlers' barricade (3D)
; In an uprising the settlers throw up a barricade
; facing the occupiers' side, stay behind it and fire from it, and charge out when
; they see we are winning (three quarters of the occupiers down). Pieces from the
; game (barricades, sandbags); deleted when the fight ends. With CK part M the
; settlers go into the Barricaders collection, whose package (also in combat) keeps
; them at BarricadeSpot; before it they are walked back to it.
int BARRICADE_SPOT_ALIAS = 20 Const  ; reference alias (CK part M)
int BARRICADERS_ALIAS = 21 Const     ; ref collection alias (CK part M)
ObjectReference BarricadeAnchor
ObjectReference[] BarricadePieces
bool SettlersCharged = false

Function RaiseBarricade(ObjectReference akBench, string asEnemy)
    if !akBench
        return
    endif
    BarricadeAnchor = SetMarker(BarricadeAnchor)
    if !BarricadeAnchor
        return
    endif
    float side = SideOfHome(akBench, asEnemy)
    BarricadeAnchor.SetPosition(akBench.GetPositionX() + 500.0 * Math.Sin(side), akBench.GetPositionY() + 500.0 * Math.Cos(side), akBench.GetPositionZ())
    BarricadeAnchor.MoveToNearestNavmeshLocation()
    BarricadeAnchor.SetAngle(0.0, 0.0, side)
    BarricadePieces = new ObjectReference[0]
    SettlersCharged = false
    ; The owner's picture: a street barricade of junk, not a line of concrete blocks.
    ; Front row: settler-built junk walls and trash piles across the occupiers' way, with
    ; gaps; behind them sandbags and brick rubble to fire from.
    int[] forms = new int[9]
    forms[0] = 0x001B4ABA  ; workshop_JunkWall01A
    forms[1] = 0x001C9AF1  ; TrashPileWall03_Gravel
    forms[2] = 0x001D15DF  ; JunkWall04
    forms[3] = 0x001B4ABB  ; workshop_JunkWall02
    forms[4] = 0x001D15E1  ; JunkWall05
    forms[5] = 0x00072A0C  ; sandbags (second row)
    forms[6] = 0x0024612A  ; DebrisPileLargeBrick01noAlpha
    forms[7] = 0x00072A0C
    forms[8] = 0x0024612B  ; DebrisPileLargeBrick02noAlpha
    int k = 0
    while k < forms.Length
        Form base = Game.GetFormFromFile(forms[k], "Fallout4.esm")
        if base
            ObjectReference piece = BarricadeAnchor.PlaceAtMe(base)
            if piece
                float across = (k - 2) * 260.0  ; front row, with gaps
                float back = 0.0
                if k >= 5
                    across = (k - 6.5) * 300.0
                    back = -220.0  ; the row behind, on our side
                endif
                piece.MoveTo(BarricadeAnchor, across * Math.Cos(side) + back * Math.Sin(side), -across * Math.Sin(side) + back * Math.Cos(side), 0.0)
                piece.MoveToNearestNavmeshLocation()  ; on the ground, never on water
                piece.SetAngle(0.0, 0.0, side)
                BarricadePieces.Add(piece)
            endif
        endif
        k += 1
    endwhile
    ReferenceAlias spot = GetAlias(BARRICADE_SPOT_ALIAS) as ReferenceAlias
    if spot
        spot.ForceRefTo(BarricadeAnchor)
    endif
    Debug.Notification("The settlers throw up a barricade!")
EndFunction

; Lets the settlers go: out of the collection, back to their own AI.
Function ReleaseBarricaders()
    RefCollectionAlias holders = GetAlias(BARRICADERS_ALIAS) as RefCollectionAlias
    if !holders
        return
    endif
    int k = holders.GetCount()
    while k > 0
        k -= 1
        Actor a = holders.GetAt(k) as Actor
        holders.RemoveRef(holders.GetAt(k))
        if a
            a.EvaluatePackage()
        endif
    endwhile
EndFunction

; Each tick of the occupier fight: settlers behind the barricade until we are winning.
int BarricadeHeldCount = -1  ; settlers given to the hold package (reset with the barricade)

Function HoldBarricade(Actor[] akSettlers, Actor[] akOccupiers)
    if !BarricadeAnchor || BarricadePieces.Length == 0
        return
    endif
    if !SettlersCharged && akOccupiers.Length > 0 && DeadIn(akOccupiers) * 4 >= akOccupiers.Length * 3
        SettlersCharged = true
        ReleaseBarricaders()
        StartFighting(akSettlers, akOccupiers)
        Debug.Notification("The settlers charge out from the barricade!")
        return
    endif
    if SettlersCharged
        return
    endif
    if BarricadeHeldCount == akSettlers.Length
        return  ; all handed to the package already
    endif
    RefCollectionAlias holders = GetAlias(BARRICADERS_ALIAS) as RefCollectionAlias
    if holders  ; CK part M: the package holds them there
        int h = 0
        while h < akSettlers.Length
            Actor held = akSettlers[h]
            if held && !held.IsDead() && holders.Find(held) < 0
                holders.AddRef(held)
                held.EvaluatePackage()
            endif
            h += 1
        endwhile
        BarricadeHeldCount = akSettlers.Length
        return
    endif
    Var[] args = new Var[2]
    args[0] = BarricadeAnchor
    args[1] = 1.0
    int k = 0
    while k < akSettlers.Length
        Actor s = akSettlers[k]
        if s && !s.IsDead() && s.GetDistance(BarricadeAnchor) > 700.0
            s.CallFunctionNoWait("PathToReference", args)
        endif
        k += 1
    endwhile
EndFunction

Function LowerBarricade()
    BarricadeHeldCount = -1
    ReleaseBarricaders()
    ReferenceAlias spot = GetAlias(BARRICADE_SPOT_ALIAS) as ReferenceAlias
    if spot
        spot.Clear()
    endif
    int k = 0
    while BarricadePieces && k < BarricadePieces.Length
        if BarricadePieces[k]
            BarricadePieces[k].Disable()
            BarricadePieces[k].Delete()
        endif
        k += 1
    endwhile
    BarricadePieces = new ObjectReference[0]
EndFunction

; ---------------------------------------------------------------- chosen and automatic checkpoints
; The
; player picks a chokepoint on the holotape and orders it from anywhere, or C.H.A.S.E.
; builds by itself (switch, off on a new install). Either way one of the nearest owned
; settlements pays from its workbench (components inside junk count) and a
; construction convoy carries the materials there as scrap; it can be ambushed. The
; size of the post (and its cost) follows the site's danger (balance.json tiers).
string[] SiteIds
int SiteIndex = 0

Component Function CheckpointComponent(int aiID)
    return Game.GetFormFromFile(aiID, "Fallout4.esm") as Component
EndFunction

; How much of a component the suppliers' workbenches hold together.
int Function PooledCount(string[] asSuppliers, Component akPart)
    int total = 0
    int i = 0
    while i < asSuppliers.Length
        ObjectReference bench = NodeRef(asSuppliers[i])
        if bench
            total += bench.GetComponentCount(akPart)
        endif
        i += 1
    endwhile
    return total
EndFunction

; The materials are pooled from the 5 nearest owned settlements: the
; convoy leaves from the nearest one. Returns it, or "" if together they lack any.
string Function CheckpointPayer(string asSite, int aiTier = -1)
    int tier = aiTier
    if tier < 0
        tier = DPLC:Plugin.SiteTier(asSite)
    endif
    int[] parts = DPLC:Plugin.TierComponents(tier)
    int[] counts = DPLC:Plugin.TierCounts(tier)
    string[] suppliers = DPLC:Plugin.CheckpointSuppliers(asSite)
    if suppliers.Length == 0 || !NodeRef(suppliers[0])
        return ""
    endif
    int k = 0
    while k < parts.Length
        Component part = CheckpointComponent(parts[k])
        if !part || PooledCount(suppliers, part) < counts[k]
            return ""
        endif
        k += 1
    endwhile
    return suppliers[0]
EndFunction

; Takes aiCount of a component from the suppliers, nearest first.
Function TakePooled(string[] asSuppliers, Component akPart, int aiCount)
    int need = aiCount
    int i = 0
    while i < asSuppliers.Length && need > 0
        ObjectReference bench = NodeRef(asSuppliers[i])
        if bench
            int take = bench.GetComponentCount(akPart)
            if take > need
                take = need
            endif
            if take > 0
                bench.RemoveComponents(akPart, take, true)
                need -= take
            endif
        endif
        i += 1
    endwhile
EndFunction

; "Wood 25, Steel 20, ..." for a tier.
string Function MaterialsText(int aiTier)
    int[] parts = DPLC:Plugin.TierComponents(aiTier)
    int[] counts = DPLC:Plugin.TierCounts(aiTier)
    string text = ""
    int k = 0
    while k < parts.Length
        Component part = CheckpointComponent(parts[k])
        if k > 0
            text += ", "
        endif
        if part
            text += part.GetName() + " " + counts[k]
        endif
        k += 1
    endwhile
    return text
EndFunction

; Takes the materials from the suppliers' workbenches and sends the construction convoy
; from the payer (the nearest) with them as scrap. The convoy id, or <= 0 if refused
; (the materials go back to the payer's workbench).
int Function SendBuildConvoy(string asSite, string asPayer, bool abAutomatic, int aiTier = -1)
    int tier = aiTier
    if tier < 0
        tier = DPLC:Plugin.SiteTier(asSite)
    endif
    ObjectReference bench = NodeRef(asPayer)
    if tier < 0 || !bench || DPLC:Plugin.BuildRefusal(asPayer, asSite) != 0
        return 0  ; nothing taken yet
    endif
    float troops = DPLC:Plugin.TierTroops(tier) as float
    int[] parts = DPLC:Plugin.TierComponents(tier)
    int[] scraps = DPLC:Plugin.TierScraps(tier)
    int[] counts = DPLC:Plugin.TierCounts(tier)
    string[] suppliers = DPLC:Plugin.CheckpointSuppliers(asSite)
    Form[] items = new Form[0]
    int k = 0
    while k < parts.Length
        TakePooled(suppliers, CheckpointComponent(parts[k]), counts[k])
        items.Add(Game.GetFormFromFile(scraps[k], "Fallout4.esm"))
        k += 1
    endwhile
    float bonus = DPLC:Plugin.RecruitBonus()
    float power = DPLC:Plugin.EscortPower(troops, 0.0, 0.0, 0.0, Me().GetLevel(), bonus, 0.0)
    float morale = DPLC:Plugin.EscortMorale(troops, 0.0, 0.0, 0.0, bonus, 0.0)
    int id = DPLC:Plugin.DispatchBuild(asPayer, asSite, power, morale, items, counts, abAutomatic, tier)
    if id <= 0
        k = 0
        while k < items.Length
            if items[k]
                bench.AddItem(items[k], counts[k], true)
            endif
            k += 1
        endwhile
    endif
    return id
EndFunction

; Every tick; the plugin returns sites about once a day while the switch is on. The
; most dangerous site the nearby settlements can pay for gets the convoy.
Function CheckAutoCheckpoint()
    string[] sites = DPLC:Plugin.NextAutoCheckpoints()
    int i = 0
    while i < sites.Length
        string payer = CheckpointPayer(sites[i])
        if payer != ""
            int id = SendBuildConvoy(sites[i], payer, true)
            if id > 0
                Debug.Notification("C.H.A.S.E.: convoy #" + id + " to build at " + DPLC:Plugin.NodeName(sites[i]) + ".")
                Debug.Notification("Materials from " + DPLC:Plugin.NodeName(payer) + " and nearby.")
                return
            endif
        endif
        i += 1
    endwhile
    if sites.Length > 0
        DPLC:Plugin.NoteDiagnostic("Auto checkpoint: " + sites.Length + " sites, none paid for by nearby workbenches")
    endif
EndFunction

; Any size may be chosen (advice and a warning, no
; minimum). -1 = the size the danger advises. Checkpoints menu item 6 (CK part O).
int ChosenTier = -1

int Function BuildTier(string asSite)
    if ChosenTier >= 0 && ChosenTier < DPLC:Plugin.TierCount()
        return ChosenTier
    endif
    return DPLC:Plugin.SiteTier(asSite)
EndFunction

; Size: advised -> small -> ... -> largest -> advised.
Function HoloNextTier()
    ChosenTier += 1
    if ChosenTier >= DPLC:Plugin.TierCount()
        ChosenTier = -1
    endif
    if CurrentSite() == ""
        HoloNextSite()
    else
        ShowSite()
    endif
EndFunction

; "Establish checkpoint here" anywhere on a road. The spot
; becomes the chosen site (a node is added on the road if none is near); then choose
; the size and build it from the Checkpoints menu, by convoy like any other.
Function HoloCheckpointHere()
    Actor player = Me()
    WorldSpace ws = player.GetWorldSpace()
    string node = ""
    if ws && ws.GetFormID() == 0x3C
        node = DPLC:Plugin.RoadsideSite(TickX, TickY)
    endif
    if node == "" || DPLC:Plugin.SiteTier(node) < 0
        DPLC:Terminal.EstablishCheckpointHere()  ; off the road: the old way (nearest crossroads)
        return
    endif
    SiteIds = new string[1]
    SiteIds[0] = node
    SiteIndex = 0
    ChosenTier = -1
    if !DPLC_CheckpointMenu  ; CK part P not done yet: the Checkpoints menu builds it
        ShowSite()
        Debug.Notification("Site marked. Checkpoints menu: Size, then Build.")
        return
    endif
    ; Confirm and pick the size right here, no more menus.
    float[] at = DPLC:Plugin.NodePosition(node)
    Location loc = NodeLocation(node)
    if !loc && at.Length >= 2
        int id = DPLC:Plugin.SiteLocationNear(at[0], at[1], 8000.0)
        if id != 0
            loc = Game.GetFormFromFile(id, "Fallout4.esm") as Location
        endif
    endif
    ShowMarker(PlaceOrderMarker(at), loc)
    int count = DPLC:Plugin.TierCount()
    bool done = false
    while !done
        int tier = BuildTier(node)
        int advised = DPLC:Plugin.SiteTier(node)
        int pick = DPLC_CheckpointMenu.Show(tier + 1, count, advised + 1, DPLC:Plugin.TierTroops(tier), DPLC:Plugin.SiteDanger(node))
        if pick == 0
            ChosenTier = tier - 1
            if ChosenTier < 0
                ChosenTier = 0
            endif
        elseif pick == 1
            ChosenTier = tier + 1
            if ChosenTier >= count
                ChosenTier = count - 1
            endif
        elseif pick == 2
            done = true
            if tier < advised
                Debug.Notification("Smaller than advised: it may be overrun.")
            endif
            HoloBuildSite()  ; tells what was sent, or what is missing
        else
            done = true
            HoloClearMarker()
        endif
    endwhile
EndFunction

; CK part P: "Build a checkpoint here?" with Smaller / Bigger / Build / Cancel.
Message Property DPLC_CheckpointMenu Auto

string Function CurrentSite()
    if !SiteIds || SiteIndex >= SiteIds.Length
        return ""
    endif
    return SiteIds[SiteIndex]
EndFunction

; Next chokepoint nobody holds, the most dangerous first; the marker follows it.
Function HoloNextSite()
    string current = CurrentSite()
    SiteIds = DPLC:Plugin.CheckpointSites()  ; the list changes as checkpoints go up
    SiteIndex = 0
    if current != "" && SiteIds.Length > 0
        SiteIndex = (SiteIds.Find(current) + 1) % SiteIds.Length  ; gone (-1): the first
    endif
    ShowSite()
EndFunction

Function ShowSite()
    string site = CurrentSite()
    string autoText = "OFF"
    if DPLC:Plugin.AutoCheckpoints()
        autoText = "ON"
    endif
    string text = "CHECKPOINT SITE\n"
    if site == ""
        HoloClearMarker()
        text += "None: every chokepoint is held.\n"
    else
        ShowMarker(PlaceOrderMarker(DPLC:Plugin.NodePosition(site)), NodeLocation(site))  ; roads.json "location" names it
        int advised = DPLC:Plugin.SiteTier(site)
        int tier = BuildTier(site)
        text += DPLC:Plugin.NodeName(site) + " (" + (SiteIndex + 1) + " of " + SiteIds.Length + ")\n"
        text += "Danger " + DPLC:Plugin.SiteDanger(site) + ". Advised: " + DPLC:Plugin.TierName(advised) + "\n"
        text += "Size: " + DPLC:Plugin.TierName(tier)
        if ChosenTier < 0
            text += " (advised)\n"
        else
            text += " (your choice)\n"
        endif
        if tier < advised
            text += "WARNING: too small for this danger. Likely overrun.\n"
        elseif tier > advised
            text += "Bigger than needed: costs more men and materials.\n"
        endif
        text += "Needs: " + MaterialsText(tier) + "\n"
        string payer = CheckpointPayer(site, tier)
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

Function HoloBuildSite()
    string site = CurrentSite()
    if site == ""
        HoloNextSite()
        return
    endif
    int tier = BuildTier(site)
    int troops = DPLC:Plugin.TierTroops(tier)
    if DPLC:Plugin.Manpower() < troops as float
        Debug.MessageBox("This checkpoint needs " + troops + " soldiers. Not enough to spare.")
        return
    endif
    string payer = CheckpointPayer(site, tier)
    if payer == ""
        Debug.MessageBox("The 5 settlements nearest to " + DPLC:Plugin.NodeName(site) + " lack some of the materials.")
        return
    endif
    int id = SendBuildConvoy(site, payer, false, tier)
    ChosenTier = -1  ; the next site starts from the advice again
    if id <= 0
        Debug.MessageBox("C.H.A.S.E.: cannot send the convoy (site taken, or no road).")
        return
    endif
    HoloClearMarker()
    SiteIds = new string[0]  ; the next "Next site" starts from the most dangerous again
    Debug.MessageBox("Construction convoy #" + id + " left " + DPLC:Plugin.NodeName(payer) + " for " + DPLC:Plugin.NodeName(site) + ".\n" + troops + " soldiers. Then " + (DPLC:Plugin.CheckpointBuildHours() as int) + " h to build.")
EndFunction

; ---------------------------------------------------------------- checkpoint 3D sets
; The checkpoint nearest to the player gets its set of vanilla objects (balance.json
; "built" / "building" per tier) and its soldiers while he is near; all of it is
; deleted when he leaves or the post changes (built, mothballed, lost, taken). One set
; at a time; nothing is placed indoors. An enemy post stands in its faction's look with
; its soldiers; when the player has killed them all, the post is ours.
ObjectReference[] SetRefs
Actor[] SetSoldiers
Actor[] SetCorpses
string SetNode = ""
int SetStage = 0
string SetFaction = ""
ObjectReference SetAnchor  ; two persistent markers, placed once and moved
ObjectReference SetCursor

Function CheckCheckpointSet()
    Actor player = Me()
    bool outdoors = TickOutdoors
    float[] ranges = DPLC:Plugin.CheckpointSetRanges()
    if SetNode != ""
        float[] at = DPLC:Plugin.NodePosition(SetNode)
        bool far = !outdoors || at.Length < 3 || PlayerDist(at[0], at[1]) > ranges[1]
        if !far && SetFaction != "" && SetSoldiersDead() && DPLC:Plugin.PostClearedByPlayer(SetNode)
            ClearCheckpointSet(true)  ; ours now: our set goes up, their dead stay for now
            return
        endif
        if !far && DPLC:Plugin.CheckpointStage(SetNode) == SetStage && DPLC:Plugin.CheckpointFaction(SetNode) == SetFaction
            return
        endif
        ClearCheckpointSet(!far)
    endif
    if outdoors
        string node = DPLC:Plugin.NearestCheckpoint(TickX, TickY, ranges[0])
        if node != ""
            SpawnCheckpointSet(node)
        endif
    endif
EndFunction

; The player's position and whether he is in the Commonwealth outdoors, read once at
; the start of each tick and of each holotape action (DPLC:Plugin.PlayerSpot): asking
; the game each time (GetPositionX, GetWorldSpace) waits a frame per call.
float TickX = 0.0
float TickY = 0.0
float TickZ = 0.0
bool TickOutdoors = false

Actor ThePlayer  ; Me(), asked once

Actor Function Me()
    if !ThePlayer
        ThePlayer = Game.GetPlayer()
    endif
    return ThePlayer
EndFunction

Function ReadPlayerSpot()
    float[] spot = DPLC:Plugin.PlayerSpot()
    if spot.Length >= 4
        TickX = spot[0]
        TickY = spot[1]
        TickZ = spot[2]
        TickOutdoors = spot[3] > 0.5
    endif
EndFunction

float Function PlayerDist(float afX, float afY)
    float dx = TickX - afX
    float dy = TickY - afY
    return Math.Sqrt(dx * dx + dy * dy)
EndFunction

float Function FlatDistance(ObjectReference akRef, float afX, float afY)
    float dx = akRef.GetPositionX() - afX
    float dy = akRef.GetPositionY() - afY
    return Math.Sqrt(dx * dx + dy * dy)
EndFunction

; A persistent marker next to the Commonwealth anchor (SetPosition never changes cells).
ObjectReference Function SetMarker(ObjectReference akMarker)
    ObjectReference anchor = Game.GetFormFromFile(WorldAnchorID, "Fallout4.esm") as ObjectReference
    if !anchor
        return None
    endif
    if akMarker
        akMarker.MoveTo(anchor)
        return akMarker
    endif
    return anchor.PlaceAtMe(XMarkerHeading, 1, true)
EndFunction

; Puts the cursor on the ground at (x, y): the nearest navmesh gives the height, but
; if that navmesh is further off than a step, the cursor keeps the planned x, y.
Function MoveCursor(float afX, float afY, float afZ)
    SetCursor.SetPosition(afX, afY, afZ)
    SetCursor.MoveToNearestNavmeshLocation()
    float dx = SetCursor.GetPositionX() - afX
    float dy = SetCursor.GetPositionY() - afY
    if dx * dx + dy * dy > 96.0 * 96.0
        SetCursor.SetPosition(afX, afY, SetCursor.GetPositionZ())
    endif
EndFunction

Function SpawnCheckpointSet(string asNode)
    int stage = DPLC:Plugin.CheckpointStage(asNode)
    if stage == 0
        return
    endif
    SetAnchor = SetMarker(SetAnchor)
    SetCursor = SetMarker(SetCursor)
    if !SetAnchor || !SetCursor
        return
    endif
    int tier = DPLC:Plugin.CheckpointTierAt(asNode)
    string owner = DPLC:Plugin.CheckpointFaction(asNode)  ; "" ours
    ; The DLL finds the asphalt and the clear ground from what is loaded around the node.
    float[] plan = DPLC:Plugin.PlanCheckpointSet(asNode, tier, stage == 1)
    if plan.Length < 7
        return
    endif
    float z = plan[2]
    SetAnchor.SetPosition(plan[0], plan[1], z)
    int pieces = plan[5] as int
    int spots = plan[6] as int
    int first = 7 + pieces * 6  ; where the spots start
    SetRefs = new ObjectReference[0]
    SetSoldiers = new Actor[0]
    int i = 0
    while i < pieces
        int p = 7 + i * 6
        int formId = plan[p + 4] as int  ; this slot's variant at this site, in the look
        Form base = Game.GetFormFromFile(formId, "Fallout4.esm")
        if base && plan[p] > 0.5
            MoveCursor(plan[p + 1], plan[p + 2], z)
            SetCursor.SetPosition(SetCursor.GetPositionX(), SetCursor.GetPositionY(), SetCursor.GetPositionZ() + plan[p + 5])
            ObjectReference piece = SetCursor.PlaceAtMe(base, 1, false, false, true)
            if piece
                piece.SetAngle(0.0, 0.0, plan[p + 3])
                SetRefs.Add(piece)
                DPLC:Plugin.NoteDiagnostic("  piece " + i + " " + formId + " at " + (piece.GetPositionX() as int) + ", " + (piece.GetPositionY() as int) + ", " + (piece.GetPositionZ() as int))
            endif
        elseif base
            DPLC:Plugin.NoteDiagnostic("  piece " + i + " " + formId + " left out (no clear ground)")
        endif
        i += 1
    endwhile
    if stage != 3  ; a mothballed post stands empty
        ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(owner), "Fallout4.esm") as ActorBase
        int troops = DPLC:Plugin.CheckpointTroopsAt(asNode)
        int guardSpots = spots - 1  ; the last spot is the Brahmin's
        if guardSpots < 1
            guardSpots = 1
        endif
        int k = 0
        while soldier && k < troops && spots > 0
            int s = k % guardSpots
            MoveCursor(plan[first + s * 2], plan[first + s * 2 + 1], z)
            Actor man = SetCursor.PlaceActorAtMe(soldier)
            if man
                man.SetAngle(0.0, 0.0, plan[3])
                SetRefs.Add(man)
                SetSoldiers.Add(man)
            endif
            k += 1
        endwhile
        if stage == 1 && LvlBrahmin && spots > 0
            MoveCursor(plan[first + (spots - 1) * 2], plan[first + (spots - 1) * 2 + 1], z)
            SetRefs.Add(SetCursor.PlaceActorAtMe(LvlBrahmin))
        endif
    endif
    SetNode = asNode
    SetStage = stage
    SetFaction = owner
    DPLC:Plugin.NoteDiagnostic("Checkpoint set at " + asNode + " (" + owner + "): stage " + stage + ", tier " + tier + ", " + SetRefs.Length + " refs, heading " + plan[3] + ", mirrored " + plan[4] + ", road spot " + (plan[0] as int) + ", " + (plan[1] as int) + ", " + (z as int))
EndFunction

; Deletes the set. abKeepDead: the dead stay where they fell (an enemy post just taken
; in front of the player) until the set is cleared again.
Function ClearCheckpointSet(bool abKeepDead = false)
    if SetRefs
        int i = 0
        while i < SetRefs.Length
            Actor body = SetRefs[i] as Actor
            if abKeepDead && body && body.IsDead()
                SetCorpses.Add(body)
            elseif SetRefs[i]
                SetRefs[i].Disable()
                SetRefs[i].Delete()
            endif
            i += 1
        endwhile
    endif
    if !abKeepDead && SetCorpses
        int k = 0
        while k < SetCorpses.Length
            if SetCorpses[k]
                SetCorpses[k].Delete()  ; gone once the player has left
            endif
            k += 1
        endwhile
        SetCorpses = new Actor[0]
    endif
    SetRefs = new ObjectReference[0]
    SetSoldiers = new Actor[0]
    SetNode = ""
    SetStage = 0
    SetFaction = ""
EndFunction

; An enemy post's soldiers all dead in front of the player: the post is ours.
bool Function SetSoldiersDead()
    if !SetSoldiers || SetSoldiers.Length == 0
        return false
    endif
    int i = 0
    while i < SetSoldiers.Length
        if SetSoldiers[i] && !SetSoldiers[i].IsDead()
            return false
        endif
        i += 1
    endwhile
    return true
EndFunction

; ---------------------------------------------------------------- distant battles
; Battles under way off-screen are seen and heard. Toward
; the nearest one: shell bursts in the sky (high enough to hurt nobody), a smoke
; column on the ground, now and then vertibirds flying that way (static models kept
; far from the player and deleted before he can see their rotors stand still). Gunner
; vertibirds always; ours only when the player has vertibirds (the Brotherhood
; friendly, or destroyed: Preston then gives the Minutemen theirs). Everything is
; placed within the loaded cells and deleted after a while, on load, and when the
; battle ends.
; Seen in game 2026-11-11: never any smoke or bursts. A battle had to be 8000-60000
; away (one battle at a time, walked to, never was), and the effects landed 5500-7000
; out, often in cells not loaded. Now a battle counts from 2500 out (the player
; walking up to it hears and sees it first), the effects land at most DISTANT_SHOW
; out and closer for a near battle, and bursts are artillery shells lower in the sky.
int DISTANT_MIN = 2500 Const        ; closer than this the player is at the battle
int DISTANT_MAX = 60000 Const
float DISTANT_SHOW = 3500.0 Const   ; effects at most this far from the player, toward the battle
int DistantLoggedAt = 0             ; distance (/1000) of the battle last logged
float VERTIBIRD_CLEAR = 4000.0 Const  ; a vertibird never comes closer than this
int SMOKE_TICKS = 36 Const          ; a smoke column stays about 3 minutes (5 s ticks)
ObjectReference DistantCursor
ObjectReference DistantSmoke
int DistantSmokeTicks = 0
ObjectReference DistantPlume      ; a long plume farther off (2026-11-11)
int DistantPlumeTicks = 0

; Fallout4.esm explosions for the bursts over a distant battle, weighted.
int Function BurstForm()
    float r = Utility.RandomFloat()
    if r < 0.35
        return 0x0001F8C5  ; ExplosionGrenadeShell
    elseif r < 0.6
        return 0x000FD3AA  ; ExplosionMissileShell
    elseif r < 0.85
        return 0x000E574F  ; fragGrenadeExplosion
    endif
    return 0x000AE812      ; MinArtilleryExplosion (the big one, now rarer)
EndFunction

; Fallout4.esm smoke on the ground over a distant battle.
int Function SmokeForm()
    float r = Utility.RandomFloat()
    if r < 0.35
        return 0x001DA026  ; FXFireMedSmokey01: fire and smoke
    elseif r < 0.65
        return 0x000D5E82  ; FXSmokeLargeClose01: thick smoke
    elseif r < 0.9
        return 0x00246746  ; FXFirePrydwenSmokey: a burning wreck
    endif
    return 0x001DA026      ; (wall flames dropped 2026-11-12: heavy on FPS)
EndFunction
ObjectReference DistantVertibird
int DistantVertibirdTicks = 0
float DistantVertibirdStartX = 0.0
float DistantVertibirdStartY = 0.0
bool VertibirdStuck = false        ; a static that would not move: no more passes
int DistantQuietTicks = 0

; Heading (degrees clockwise from north) of the direction (dx, dy).
float Function HeadingOf(float afDx, float afDy)
    if afDy == 0.0
        if afDx >= 0.0
            return 90.0
        endif
        return 270.0
    endif
    float h = Math.atan(afDx / afDy)
    if afDy < 0.0
        h += 180.0
    elseif afDx < 0.0
        h += 360.0
    endif
    return h
EndFunction

; [x, y] of the nearest battle within the distant range, empty if none, and its
; faction index (1 gunners) in [2].
float[] Function NearestDistantBattle(Actor akPlayer)
    float[] spots = DPLC:Plugin.BattleSpots()
    float[] best = new float[0]
    float bestDist = DISTANT_MAX as float
    int i = 0
    while i + 3 < spots.Length
        float d = PlayerDist(spots[i], spots[i + 1])
        if d >= DISTANT_MIN && d <= bestDist
            bestDist = d
            best = new float[3]
            best[0] = spots[i]
            best[1] = spots[i + 1]
            best[2] = spots[i + 3]
        endif
        i += 4
    endwhile
    return best
EndFunction

; A point afDistance from the player toward (afX, afY), sideways by afSide.
float[] Function TowardBattle(Actor akPlayer, float afX, float afY, float afDistance, float afSide)
    float dx = afX - TickX
    float dy = afY - TickY
    float len = Math.Sqrt(dx * dx + dy * dy)
    float[] p = new float[2]
    if len < 1.0
        return p
    endif
    dx /= len
    dy /= len
    p[0] = TickX + dx * afDistance + dy * afSide
    p[1] = TickY + dy * afDistance - dx * afSide
    return p
EndFunction

bool Function OurVertibirds()
    int bos = DPLC:Plugin.FactionStandingOf("brotherhood")
    return bos == 1 || bos == 4  ; friendly, or destroyed (Preston's vertibirds)
EndFunction

Function CheckDistantBattle()
    Actor player = Me()
    TickDistantObjects(player)
    if !TickOutdoors || Battle3DId != 0
        GunfireLeft = 0  ; the player is in the fight now, or inside: its own sounds
        return
    endif
    float[] battle = NearestDistantBattle(player)
    if battle.Length < 3
        DistantQuietTicks += 1
        GunfireLeft = 0
        if DistantQuietTicks > 2
            ClearDistantBattle()  ; the battle is over
        endif
        return
    endif
    DistantQuietTicks = 0
    float dist = PlayerDist(battle[0], battle[1])
    if (dist / 1000.0) as int != DistantLoggedAt
        DistantLoggedAt = (dist / 1000.0) as int
        DPLC:Plugin.NoteDiagnostic("Distant battle effects: battle " + (dist as int) + " away")
    endif
    ; Seen in game 2026-11-12/13: shell bursts in mid-air, a vertibird hanging still,
    ; thin smoke, and gunfire that stayed in one spot and kept going after the battle
    ; (auto-fire sounds loop until stopped). Now everything is at the battle itself,
    ; on its ground (while that ground is loaded): fires with a tall plume over them,
    ; explosions now and then, and single shots in bursts.
    ; Measured 2026-11-13: ~150 ms a tick, the ground being searched for every effect.
    ; Now up to GROUND_SPOTS spots are found once per battle (one per tick) and every
    ; fire, plume and explosion is set on one of them.
    if dist <= DISTANT_SMOKE_MAX
        if GroundCount == 0 || Math.Abs(GroundForX - battle[0]) > 500.0 || Math.Abs(GroundForY - battle[1]) > 500.0
            if GroundCount > 0
                ClearDistantBattle()  ; another battle: its own ground
            endif
            GroundCount = 0
            GroundForX = battle[0]
            GroundForY = battle[1]
        endif
        if GroundCount < GROUND_SPOTS
            FindGroundSpot(battle)
        endif
        if GroundCount > 0
            if !DistantPlume
                DistantPlume = PlaceOnGround(0, PlumeForm())
                DistantPlumeTicks = SMOKE_TICKS * 2
            endif
            if !DistantSmoke
                DistantSmoke = PlaceOnGround(0, FireForm())
                DistantSmokeTicks = SMOKE_TICKS
            endif
            if Utility.RandomFloat() < 0.35
                PlaceOnGround(Utility.RandomInt(0, GroundCount - 1), BoomForm())  ; goes by itself
            endif
        endif
    endif
    if dist <= DISTANT_GUNFIRE_MAX && GunfireLeft <= 0 && Utility.RandomFloat() < 0.8
        StartGunfire(player, battle, dist)
    endif
EndFunction

float DISTANT_SMOKE_MAX = 11000.0 Const    ; farther, the ground there is not loaded
float DISTANT_GUNFIRE_MAX = 14000.0 Const
float GUNFIRE_EARSHOT = 4500.0 Const       ; shots farther than this are not heard

; Ground spots at the battle: found once (navmesh), then reused.
int GROUND_SPOTS = 3 Const
float[] GroundX
float[] GroundY
float[] GroundZ
int GroundCount = 0
float GroundForX = 0.0
float GroundForY = 0.0

; One more spot on the battle's ground, if that ground is loaded (else nothing to
; stand on: the spot snaps somewhere else and is not kept).
Function FindGroundSpot(float[] afBattle)
    if !GroundX || GroundX.Length != GROUND_SPOTS
        GroundX = new float[3]
        GroundY = new float[3]
        GroundZ = new float[3]
    endif
    DistantCursor = SetMarker(DistantCursor)
    if !DistantCursor
        return
    endif
    float spread = 200.0 + GroundCount * 300.0  ; the first in the middle, the others around
    float wantX = afBattle[0] + Utility.RandomFloat(-spread, spread)
    float wantY = afBattle[1] + Utility.RandomFloat(-spread, spread)
    DistantCursor.SetPosition(wantX, wantY, TickZ)
    DistantCursor.MoveToNearestNavmeshLocation()
    float x = DistantCursor.GetPositionX()
    float y = DistantCursor.GetPositionY()
    if Math.Sqrt((x - wantX) * (x - wantX) + (y - wantY) * (y - wantY)) > 1500.0
        return
    endif
    GroundX[GroundCount] = x
    GroundY[GroundCount] = y
    GroundZ[GroundCount] = DistantCursor.GetPositionZ()
    GroundCount += 1
EndFunction

ObjectReference Function PlaceOnGround(int aiSpot, int aiForm)
    Form fx = Game.GetFormFromFile(aiForm, "Fallout4.esm")
    if !fx || !DistantCursor || aiSpot >= GroundCount
        return None
    endif
    DistantCursor.SetPosition(GroundX[aiSpot], GroundY[aiSpot], GroundZ[aiSpot])
    return DistantCursor.PlaceAtMe(fx, 1, false, false, true)
EndFunction

int Function PlumeForm()
    if Utility.RandomFloat() < 0.5
        return 0x00212E6F  ; SmokeDiamondCityReactor
    endif
    return 0x0021113D  ; SmokeSaugusFoundry
EndFunction

int Function FireForm()
    if Utility.RandomFloat() < 0.5
        return 0x001DA028  ; FXFireBigWallFlames
    endif
    return 0x001DA026  ; FXFireMedSmokey01
EndFunction

int Function BoomForm()
    float roll = Utility.RandomFloat()
    if roll < 0.15
        return 0x00089706  ; ExplosionAutomotiveCar05Stage3 (a wreck goes up)
    elseif roll < 0.4
        return 0x001D412E  ; ExplosionMolotovCocktail
    endif
    return 0x000E574F  ; fragGrenadeExplosion
EndFunction

; Gunfire from the battle: single shots of the enemy's guns and ours, in bursts. Shot
; at the battle itself once the player is within earshot, else at the edge of
; earshot toward it; the spot is taken again for every burst, so it follows him.
int GUNFIRE_TIMER = 2 Const
int GunfireLeft = 0
bool GunfireGunners = false
ObjectReference GunfireSpot

Function StartGunfire(Actor akPlayer, float[] afBattle, float afDist)
    float out = afDist
    if out > GUNFIRE_EARSHOT
        out = GUNFIRE_EARSHOT
    endif
    float[] at = TowardBattle(akPlayer, afBattle[0], afBattle[1], out, Utility.RandomFloat(-300.0, 300.0))
    GunfireSpot = SetMarker(GunfireSpot)
    if !GunfireSpot
        return
    endif
    GunfireSpot.SetPosition(at[0], at[1], TickZ + 100.0)
    GunfireGunners = afBattle[2] == 1.0
    GunfireLeft = Utility.RandomInt(4, 10)
    StartTimer(Utility.RandomFloat(0.1, 1.5), GUNFIRE_TIMER)
EndFunction

; Single-shot sounds only: the auto-fire ones loop until stopped.
Function FireDistantShot()
    if GunfireLeft <= 0 || !GunfireSpot
        GunfireLeft = 0
        return
    endif
    GunfireLeft -= 1
    int id = 0x0001326E  ; WPNRifleLaserMusketFire (ours)
    float roll = Utility.RandomFloat()
    if roll < 0.55
        if GunfireGunners
            id = 0x002044AA  ; WPNRifleAFireSemi (combat rifle)
            if roll < 0.12
                id = 0x000195AE  ; WPNShotgunAFire
            endif
        else
            id = 0x0001DC64  ; WPNRifleHandmadePipeAFire
            if roll < 0.15
                id = 0x000195AE  ; WPNShotgunAFire
            elseif roll < 0.25
                id = 0x00055F98  ; WPNPistolHandmadeRevolverAFire
            endif
        endif
    elseif roll < 0.7
        id = 0x000EE6B8  ; WPNRifleHuntingAFire, on our side
    endif
    Sound shot = Game.GetFormFromFile(id, "Fallout4.esm") as Sound
    if shot
        shot.Play(GunfireSpot)
    endif
    if GunfireLeft > 0
        float gap = Utility.RandomFloat(0.12, 0.25)  ; rapid shots: a burst
        if Utility.RandomFloat() < 0.3
            gap = Utility.RandomFloat(0.6, 2.0)  ; a pause between bursts
        endif
        StartTimer(gap, GUNFIRE_TIMER)
    endif
EndFunction

Function StartVertibirdPass(Actor akPlayer, float[] afBattle)
    Form bird = Game.GetFormFromFile(0x00028A1D, "Fallout4.esm")  ; Vertibird01 (static)
    if !bird
        return
    endif
    float side = VERTIBIRD_CLEAR + 1500.0
    if Utility.RandomFloat() < 0.5
        side = -side
    endif
    ; From behind the player, sideways, across to the battle's side of the sky.
    float[] from = TowardBattle(akPlayer, afBattle[0], afBattle[1], -3000.0, side)
    float[] to = TowardBattle(akPlayer, afBattle[0], afBattle[1], 9000.0, side)
    float z = TickZ + 2200.0
    DistantCursor.SetPosition(from[0], from[1], z)
    DistantVertibird = DistantCursor.PlaceAtMe(bird, 1, false, false, true)
    if !DistantVertibird
        return
    endif
    float heading = HeadingOf(to[0] - from[0], to[1] - from[1])
    DistantVertibird.SetAngle(0.0, 0.0, heading)
    DistantVertibird.TranslateTo(to[0], to[1], z + 300.0, 0.0, 0.0, heading, 1400.0)
    DistantVertibirdTicks = 10  ; 12000 units at 1400 a second, then gone
    DistantVertibirdStartX = DistantVertibird.GetPositionX()
    DistantVertibirdStartY = DistantVertibird.GetPositionY()
    DPLC:Plugin.NoteDiagnostic("Distant battle: vertibird pass from " + (from[0] as int) + ", " + (from[1] as int) + " heading " + (heading as int))
EndFunction

; Ages the effects; anything the player walked right up to goes. Seen in game
; 2026-11-12: a vertibird hung still in the sky; Delete alone left it in view, so
; everything here is disabled first. Vertibird passes are off; one left from an
; older version goes at once.
Function TickDistantObjects(Actor akPlayer)
    if DistantPlume
        DistantPlumeTicks -= 1
        if DistantPlumeTicks <= 0 || (GroundCount > 0 && PlayerDist(GroundX[0], GroundY[0]) < 1200.0)
            RemoveEffect(DistantPlume)
            DistantPlume = None
        endif
    endif
    if DistantSmoke
        DistantSmokeTicks -= 1
        if DistantSmokeTicks <= 0 || (GroundCount > 0 && PlayerDist(GroundX[0], GroundY[0]) < 1200.0)
            RemoveEffect(DistantSmoke)
            DistantSmoke = None
        endif
    endif
    if DistantVertibird
        DistantVertibird.StopTranslation()
        RemoveEffect(DistantVertibird)
        DistantVertibird = None
    endif
EndFunction

Function RemoveEffect(ObjectReference akRef)
    if akRef
        akRef.Disable()
        akRef.Delete()
    endif
EndFunction

Function ClearDistantBattle()
    GroundCount = 0
    RemoveEffect(DistantPlume)
    DistantPlume = None
    RemoveEffect(DistantSmoke)
    DistantSmoke = None
    if DistantVertibird
        DistantVertibird.StopTranslation()
        RemoveEffect(DistantVertibird)
        DistantVertibird = None
    endif
    GunfireLeft = 0
EndFunction

; Blowing up our own posts: pick one (nearest first, the
; marker follows), then blow it up. During a raid the defenders fall back in order.
string[] OwnPostIds
int OwnPostIndex = 0

Function HoloNextOwnPost()
    Actor player = Me()
    string current = ""
    if OwnPostIds && OwnPostIndex < OwnPostIds.Length
        current = OwnPostIds[OwnPostIndex]
    endif
    OwnPostIds = DPLC:Plugin.OwnCheckpoints(TickX, TickY)
    OwnPostIndex = 0
    if OwnPostIds.Length == 0
        HoloClearMarker()
        Debug.MessageBox("C.H.A.S.E.: we hold no checkpoint.")
        return
    endif
    if current != ""
        OwnPostIndex = (OwnPostIds.Find(current) + 1) % OwnPostIds.Length
    endif
    string post = OwnPostIds[OwnPostIndex]
    ShowMarker(PlaceOrderMarker(DPLC:Plugin.NodePosition(post)), NodeLocation(post))
    Debug.MessageBox("Our post at " + DPLC:Plugin.NodeName(post) + " (" + (OwnPostIndex + 1) + " of " + OwnPostIds.Length + "), " + DPLC:Plugin.CheckpointTroopsAt(post) + " men.\nBlow it up: nothing is left for the enemy; the men come home.")
EndFunction

Function HoloScuttle()
    if !OwnPostIds || OwnPostIndex >= OwnPostIds.Length
        HoloNextOwnPost()
        return
    endif
    string post = OwnPostIds[OwnPostIndex]
    if DPLC:Plugin.ScuttleCheckpoint(post)
        HoloClearMarker()
        OwnPostIds = new string[0]
        if post == SetNode
            ClearCheckpointSet()  ; it is gone in 3D too
        endif
    else
        Debug.MessageBox("C.H.A.S.E.: " + DPLC:Plugin.NodeName(post) + " is not ours any more.")
    endif
EndFunction

Function HoloToggleAutoCheckpoints()
    bool on = !DPLC:Plugin.AutoCheckpoints()
    DPLC:Plugin.SetAutoCheckpoints(on)
    if on
        Debug.MessageBox("Automatic checkpoints: ON.\nAt most one a day, on the most dangerous chokepoint: a convoy brings materials from a nearby workbench.")
    else
        Debug.MessageBox("Automatic checkpoints: OFF.\nThe ones already built stay; quiet ones are left unmanned.")
    endif
EndFunction

Function GiveHolotape()
    if DPLC_ChaseHolotape && !HolotapeGiven
        HolotapeGiven = true
        if Me().GetItemCount(DPLC_ChaseHolotape) == 0
            Me().AddItem(DPLC_ChaseHolotape)
        endif
    endif
EndFunction

Function HoloSetKind(int aiKind)
    OrderKind = aiKind
    Actor player = Me()
    OrderTargetIds = DPLC:Plugin.OrderTargets(aiKind, TickX, TickY)
    OrderIndex = 0
    int[] plans = DPLC:Plugin.OrderPlans(aiKind)
    if plans.Length > 0 && plans.Find(OrderPlan) < 0
        OrderPlan = plans[0]  ; the old plan does not suit this kind of order
    endif
    MarkOrderTarget()
    ShowOrder()
EndFunction

Function HoloNextTarget()
    if !OrderTargetIds || OrderTargetIds.Length == 0
        HoloSetKind(OrderKind)
        return
    endif
    OrderIndex = (OrderIndex + 1) % OrderTargetIds.Length
    MarkOrderTarget()
    ShowOrder()
EndFunction

; Only the plans that suit the kind of order.
Function HoloNextPlan()
    int[] plans = DPLC:Plugin.OrderPlans(OrderKind)
    if plans.Length == 0
        OrderPlan = (OrderPlan + 1) % PLAN_COUNT
    else
        OrderPlan = plans[(plans.Find(OrderPlan) + 1) % plans.Length]  ; Find -1 -> the first
    endif
    ShowOrder()
EndFunction

Function HoloSetTroops(int aiPreset)
    OrderTroops = aiPreset
    ShowOrder()
EndFunction

string Function OrderTarget()
    if !OrderTargetIds || OrderIndex >= OrderTargetIds.Length
        return ""
    endif
    return OrderTargetIds[OrderIndex]
EndFunction

string Function OrderKindName(int aiKind)
    if aiKind == ORDER_RAID
        return "Raid"
    elseif aiKind == ORDER_LIBERATE
        return "Liberate"
    elseif aiKind == ORDER_POST
        return "Take enemy post"
    elseif aiKind == ORDER_DIVERSION
        return "Feint"
    endif
    return "Assault"
EndFunction

; Targets that are road nodes (a settlement, an enemy post), not sectors.
bool Function OrderOnNode()
    return OrderKind == ORDER_LIBERATE || OrderKind == ORDER_POST
EndFunction

string Function OrderTargetName(string asTarget)
    if OrderKind == ORDER_POST
        return DPLC:Plugin.NodeName(asTarget) + " (" + DPLC:Plugin.CheckpointFaction(asTarget) + ")"
    elseif OrderOnNode()
        return DPLC:Plugin.NodeName(asTarget)
    endif
    return DPLC:Plugin.ZoneName(DPLC:Plugin.FindZone(asTarget))
EndFunction

; Where an order target is: a sector by its lair's Location, a node by its own.
Location Function OrderTargetLocation(string asTarget)
    if OrderOnNode()
        Location own = NodeLocation(asTarget)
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
    return ZoneNameLocation(DPLC:Plugin.FindZone(asTarget))
EndFunction

; A sector's Location: its lair's, else its own (zones.json "location"), else None.
Location Function ZoneLocation(int aiZone)
    Location loc = NodeLocation(DPLC:Plugin.ZoneLair(aiZone))
    if !loc && DPLC:Plugin.ZoneLocationID(aiZone) != 0
        loc = Game.GetFormFromFile(DPLC:Plugin.ZoneLocationID(aiZone), DPLC:Plugin.ZoneLocationFile(aiZone)) as Location
    endif
    return loc
EndFunction

; For names only (the objective "C.H.A.S.E. target: ..."): a sector with no Location
; of its own (the Glowing Sea, Nahant, the Charles River) borrows the nearest
; crossroads' or settlement's, so the objective never shows [...].
Location Function ZoneNameLocation(int aiZone)
    Location loc = ZoneLocation(aiZone)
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
        loc = NodeLocation(DPLC:Plugin.NearestNodeId(at[0], at[1], 40000.0))
    endif
    return loc
EndFunction

float Function OrderTroopCount()
    float pool = DPLC:Plugin.Manpower()
    float n = OrderTroops as float
    if OrderTroops == -1
        n = Math.Floor(pool / 2.0) as float
    elseif OrderTroops == -2 || n > pool
        n = Math.Floor(pool) as float
    endif
    return n
EndFunction

Function ShowOrder()
    RefreshOrderTargets()  ; a sector may have changed hands since the list was made
    string target = OrderTarget()
    string text = "ORDER: " + OrderKindName(OrderKind) + "\n"
    if target == ""
        if OrderKind == ORDER_LIBERATE
            text += "Target: none (no settlement is occupied)\n"
        elseif OrderKind == ORDER_POST
            text += "Target: none (no enemy post)\n"
        else
            text += "Target: none (no enemy sector)\n"
        endif
    else
        text += "Target: " + OrderTargetName(target) + " (" + (OrderIndex + 1) + " of " + OrderTargetIds.Length + ")\n"
    endif
    text += "Plan: " + DPLC:Plugin.PlanName(OrderPlan) + "\n"
    text += DPLC:Plugin.PlanBlurb(OrderPlan) + "\n"
    if OrderPlan == PLAN_BARRAGE
        string guns = DPLC:Plugin.GunsLine(OrderKind, target)
        if guns == ""
            guns = "Guns: none until the Castle's guns are restored."
        endif
        text += guns + "\n"
        if target != "" && DPLC:Plugin.EffectiveOrderPlan(OrderKind, target, OrderPlan) != OrderPlan
            text += "(So it is fought as " + DPLC:Plugin.PlanName(DPLC:Plugin.EffectiveOrderPlan(OrderKind, target, OrderPlan)) + ")\n"
        endif
    endif
    text += "Commander: " + CommanderName() + "\n"
    text += "Troops: " + (OrderTroopCount() as int) + " Minutemen (reserve " + (DPLC:Plugin.Manpower() as int) + ")\n"
    if target != ""
        string problem = DPLC:Plugin.OrderProblem(OrderKind, target, OrderTroopCount(), 0.0, OrderPlan)
        float chance = DPLC:Plugin.ForecastOrder(OrderKind, target, OrderTroopCount(), 0.0, OrderPlan)
        if problem != ""
            text += "CANNOT SEND: " + problem
        elseif chance < 0.0
            text += "Win chance: refused (no troops, or already under way)"
        else
            text += "Win chance: about " + ((chance * 100.0) as int) + " percent"
            if chance < LOW_CHANCE
                text += "\nWARNING: likely to fail."
            endif
            text += RaidHint(target)
        endif
    endif
    Debug.MessageBox(text)
EndFunction

; A raid takes no ground (asked 2026-11-13: why raid a weak base instead of taking
; it?). Say what it gives, and when an assault with the same men looks likely to win.
string Function RaidHint(string asTarget)
    if OrderKind != ORDER_RAID
        return ""
    endif
    string hint = "\nRaid: loot home, them weak a few days. No ground taken."
    float take = DPLC:Plugin.ForecastOrder(ORDER_ASSAULT, asTarget, OrderTroopCount(), 0.0, PLAN_FRONTAL)
    if take >= 0.7
        hint += "\nAn assault would likely take it (about " + ((take * 100.0) as int) + " percent)."
    endif
    return hint
EndFunction

int PLAN_BARRAGE = 7 Const
float LOW_CHANCE = 0.25 Const

Function HoloSend()
    string target = OrderTarget()
    if target == ""
        ShowOrder()
        return
    endif
    float troops = OrderTroopCount()
    string problem = DPLC:Plugin.OrderProblem(OrderKind, target, troops, 0.0, OrderPlan)
    if problem != ""
        Debug.MessageBox("C.H.A.S.E.: cannot send. " + problem)
        return
    endif
    float chance = DPLC:Plugin.ForecastOrder(OrderKind, target, troops, 0.0, OrderPlan)
    if chance < 0.0
        Debug.MessageBox("C.H.A.S.E.: order refused. No troops to send, or it is already under way.")
        return
    endif
    if chance < LOW_CHANCE
        Debug.MessageBox("WARNING: about " + ((chance * 100.0) as int) + " percent. This order is likely to fail.")
    endif
    if DPLC_OrderConfirmMenu
        Location loc = OrderTargetLocation(target)
        LocationAlias where = GetAlias(ORDER_LOCATION_ALIAS) as LocationAlias
        if where && loc
            where.ForceLocationTo(loc)
            DPLC:Plugin.SetAliasText(self, ORDER_LOCATION_ALIAS, loc)
        endif
        if DPLC_OrderConfirmMenu.Show(troops, chance * 100.0) != 0
            return  ; Cancel
        endif
    endif
    ; The army marches from the nearest settlement and fights on arrival;
    ; the target marker stays so the player can meet it there.
    int id = DPLC:Plugin.StartMarch(OrderKind, target, troops, 0.0, OrderPlan)
    if id == -999999  ; no man's land and nowhere to march from: held at once
        Debug.MessageBox(OrderTargetName(target) + ": nobody holds it. " + (troops as int) + " Minutemen take it without a fight.")
        return
    endif
    if id == 0
        Debug.MessageBox("C.H.A.S.E.: order refused.")
        return
    endif
    MarkOrderTarget()
    RefreshOrderObjective()
    if id > 0
        float hours = DPLC:Plugin.MarchHoursLeft(id)
        string dark = ""
        if OrderPlan == PLAN_NIGHT && !IsNight(hours)
            dark = "\nThey lie low there until dark (20:00)."
        endif
        Debug.MessageBox(OrderKindName(OrderKind) + " on " + OrderTargetName(target) + ": army #" + id + " (" + (troops as int) + " Minutemen) is marching.\nArrives in about " + (Math.Ceiling(hours) as int) + " h." + dark + " Be there to lead it.")
        return
    endif
    id = -id  ; no settlement to march from: the battle started at once
    Debug.MessageBox(OrderKindName(OrderKind) + " on " + OrderTargetName(target) + " under way (#" + id + ", " + DPLC:Plugin.PlanName(DPLC:Plugin.EffectiveOrderPlan(OrderKind, target, OrderPlan)) + ", " + (troops as int) + " Minutemen).")
EndFunction

; While the command window is open the marker waits until it closes (placing it takes
; several frames of script calls, and every click in the window lagged for it).
bool MarkerPending = false

Function MarkOrderTarget()
    if WindowReady && UI.IsMenuOpen(WINDOW_MENU)
        MarkerPending = true
        return
    endif
    MarkerPending = false
    string target = OrderTarget()
    if target == ""
        HoloClearMarker()
        return
    endif
    Location loc = OrderTargetLocation(target)  ; may be borrowed, for the name only
    ObjectReference ref = None
    if OrderKind == ORDER_LIBERATE
        ref = NodeRef(target)
    elseif OrderKind == ORDER_POST  ; the crossroads itself
        ref = PlaceOrderMarker(DPLC:Plugin.NodePosition(target))
    endif
    if !ref && !OrderOnNode()
        ; Seen in game 2026-11-08: the game's own Location map marker (native
        ; LocationMarker) crashed the game or pointed elsewhere on 1.11.240. Our own
        ; marker goes on the sector's lair, else its centre (still dynamic).
        ref = PlaceOrderMarker(ZoneTargetPoint(DPLC:Plugin.FindZone(target)))
    endif
    ShowMarker(ref, loc)
EndFunction

; Where a sector is fought over: its lair node, else its centre.
float[] Function ZoneTargetPoint(int aiZone)
    string lair = DPLC:Plugin.ZoneLair(aiZone)
    if lair != ""
        float[] at = DPLC:Plugin.NodePosition(lair)
        if at.Length >= 3
            return at
        endif
    endif
    float[] centre = DPLC:Plugin.ZonePosition(aiZone)
    if centre.Length >= 3
        centre[2] = Me().GetPositionZ()  ; no height known: keep the compass sane
    endif
    return centre
EndFunction

; The holotape's own marker (placed once, then moved), like the SOS marker: SetPosition
; never changes cells, so it is first brought next to a persistent Commonwealth ref.
ObjectReference OrderMarker
ObjectReference Function PlaceOrderMarker(float[] afPos)
    if !afPos || afPos.Length < 3
        return None
    endif
    ObjectReference anchor = Game.GetFormFromFile(WorldAnchorID, "Fallout4.esm") as ObjectReference
    if !anchor
        return None
    endif
    if OrderMarker
        OrderMarker.MoveTo(anchor)
    else
        OrderMarker = anchor.PlaceAtMe(XMarkerHeading, 1, true)
    endif
    OrderMarker.SetPosition(afPos[0], afPos[1], afPos[2])
    return OrderMarker
EndFunction

; Show where our armies are, apart from the target marker
; (one marker on the army named after the target was read as "the target is here").
; Up to 3 armies on the march each get a marker of objective 50 "Our army on the
; march" that follows the column every tick; it goes when the army arrives. Needs CK
; part L (aliases 17-19, objective 50); does nothing before.
ObjectReference[] ArmyMarkers

; Measured 2026-11-12: about 100-130 ms every tick, even with no army on the march
; (alias lookups, clearing empty slots, the markers' positions: each waits a frame).
; Now nothing is asked of the game while no army marches and none is shown; marker
; positions are remembered; a slot is cleared only if it held a marker.
float[] ArmyMarkerX
float[] ArmyMarkerY
bool[] ArmySlotOn
int ArmyShownLast = 0

Function UpdateArmyMarkers()
    if !ArmySlotOn || ArmySlotOn.Length != ARMY_MARKER_COUNT
        ; First run (or a save from before): treat every slot as filled once, so what
        ; an older version left on the map is cleared.
        ArmySlotOn = new bool[3]
        ArmyMarkerX = new float[3]
        ArmyMarkerY = new float[3]
        ArmySlotOn[0] = true
        ArmySlotOn[1] = true
        ArmySlotOn[2] = true
        ArmyShownLast = 3
    endif
    int[] marches = DPLC:Plugin.MarchIds()
    if marches.Length == 0 && ArmyShownLast == 0
        return
    endif
    if !TickOutdoors
        return  ; inside, or elsewhere: leave the markers as they are
    endif
    ReferenceAlias first = GetAlias(ARMY_MARKER_FIRST_ALIAS) as ReferenceAlias
    if !first
        return  ; CK part L not done yet
    endif
    if !ArmyMarkers || ArmyMarkers.Length != ARMY_MARKER_COUNT
        ArmyMarkers = new ObjectReference[3]
    endif
    ObjectReference anchor = None
    int shown = 0
    int k = 0
    while k < ARMY_MARKER_COUNT
        float[] at = new float[0]
        if k < marches.Length
            at = DPLC:Plugin.ConvoyPosition(marches[k])
        endif
        ; Seen in game 2026-11-11: fast travel to the settlement an army had just left
        ; crashed on arrival. Near the player (the loaded area) there is no marker: the
        ; column itself is seen on the road (CheckMarchers); markers only far away.
        if at.Length >= 3 && PlayerDist(at[0], at[1]) <= ARMY_MARKER_NEAR
            at = new float[0]
        endif
        if at.Length >= 3
            ; Seen in game 2026-11-11: a crash as an army arrived, the marker having been
            ; moved every tick. It now moves only when the column has gone 2000 units,
            ; and never in the tick the army arrives (the slot is cleared first).
            bool place = !ArmyMarkers[k]
            float dx = ArmyMarkerX[k] - at[0]
            float dy = ArmyMarkerY[k] - at[1]
            if place || dx * dx + dy * dy > 4000000.0 || !ArmySlotOn[k]
                if !anchor
                    anchor = Game.GetFormFromFile(WorldAnchorID, "Fallout4.esm") as ObjectReference
                endif
                ReferenceAlias slot = GetAlias(ARMY_MARKER_FIRST_ALIAS + k) as ReferenceAlias
                if anchor && slot
                    if place
                        ArmyMarkers[k] = anchor.PlaceAtMe(XMarkerHeading, 1, true)
                    endif
                    ArmyMarkers[k].MoveTo(anchor)  ; SetPosition alone never changes cells
                    ArmyMarkers[k].SetPosition(at[0], at[1], at[2])
                    ArmyMarkerX[k] = at[0]
                    ArmyMarkerY[k] = at[1]
                    if !ArmySlotOn[k]
                        slot.ForceRefTo(ArmyMarkers[k])
                        ArmySlotOn[k] = true
                    endif
                endif
            endif
            if ArmySlotOn[k]
                shown += 1
            endif
        elseif ArmySlotOn[k]
            ReferenceAlias slot = GetAlias(ARMY_MARKER_FIRST_ALIAS + k) as ReferenceAlias
            if slot
                slot.Clear()
            endif
            ArmySlotOn[k] = false
        endif
        k += 1
    endwhile
    if shown > 0 && ArmyShownLast == 0
        SetObjectiveCompleted(ARMY_OBJECTIVE, false)
        SetObjectiveDisplayed(ARMY_OBJECTIVE, true, true)
    elseif shown == 0 && ArmyShownLast > 0
        SetObjectiveDisplayed(ARMY_OBJECTIVE, false)
    endif
    ArmyShownLast = shown
EndFunction

; The objective's marker on akRef (none if akRef is None), its text naming akLoc.
Function ShowMarker(ObjectReference akRef, Location akLoc)
    ReferenceAlias target = GetAlias(ORDER_TARGET_ALIAS) as ReferenceAlias
    LocationAlias where = GetAlias(ORDER_LOCATION_ALIAS) as LocationAlias
    if !target || !where
        return  ; CK part C not done yet
    endif
    if akLoc
        where.ForceLocationTo(akLoc)
    else
        where.Clear()  ; no stale name from the previous target
    endif
    DPLC:Plugin.SetAliasText(self, ORDER_LOCATION_ALIAS, akLoc)
    if !akRef
        target.Clear()
        SetObjectiveDisplayed(ORDER_OBJECTIVE, false)
        return
    endif
    target.ForceRefTo(akRef)
    ; Shown once per place: the marker waits for the window to close (MarkOrderTarget),
    ; so this pops up once. Seen 2026-11-15: picking another post moved the marker while
    ; the quest list kept the old name (it keeps the text from when it was shown), so a
    ; new place shows the objective again.
    if !IsObjectiveDisplayed(ORDER_OBJECTIVE)
        SetObjectiveCompleted(ORDER_OBJECTIVE, false)
        SetObjectiveDisplayed(ORDER_OBJECTIVE, true, true)
    elseif akLoc != ShownTargetLocation
        SetObjectiveDisplayed(ORDER_OBJECTIVE, false)
        SetObjectiveDisplayed(ORDER_OBJECTIVE, true, true)
    endif
    ShownTargetLocation = akLoc
EndFunction

Location ShownTargetLocation  ; the place the objective's text names now

; Seen in game 2026-11-08: the Pip-Boy quest list kept "C.H.A.S.E. target: Sanctuary
; Hills" (an earlier checkpoint) while the map said Kendall Hospital: the quest list
; keeps the text from when the objective was shown. Shown again once an order is sent
; or a battle is picked (not on every target cycle: no popup storm).
Function RefreshOrderObjective()
    if IsObjectiveDisplayed(ORDER_OBJECTIVE)
        SetObjectiveDisplayed(ORDER_OBJECTIVE, false)
        SetObjectiveDisplayed(ORDER_OBJECTIVE, true, true)
    endif
EndFunction

Function HoloClearMarker()
    ReferenceAlias target = GetAlias(ORDER_TARGET_ALIAS) as ReferenceAlias
    if target
        target.Clear()
    endif
    SetObjectiveDisplayed(ORDER_OBJECTIVE, false)
EndFunction

; Battles under way: cycle through them (the marker follows), change the plan, retreat.
int Function OrderBattle()
    int[] ids = DPLC:Plugin.BattleIds()
    if ids.Length == 0
        OrderBattleIndex = -1
        return 0
    endif
    if OrderBattleIndex < 0 || OrderBattleIndex >= ids.Length
        OrderBattleIndex = ids.Length - 1  ; the newest
    endif
    return ids[OrderBattleIndex]
EndFunction

Function HoloNextBattle()
    int[] ids = DPLC:Plugin.BattleIds()
    if ids.Length == 0
        OrderBattleIndex = -1
        ShowMarches()
        return
    endif
    OrderBattleIndex = (OrderBattleIndex + 1) % ids.Length
    int battle = ids[OrderBattleIndex]
    string place = DPLC:Plugin.BattlePlace(battle)
    Location loc = NodeLocation(place)
    if !loc
        loc = ZoneLocation(DPLC:Plugin.BattleZone(battle))  ; a sector with no lair node
    endif
    ObjectReference ref = NodeRef(place)
    if !ref
        ref = PlaceOrderMarker(DPLC:Plugin.BattlePosition(battle))  ; never the game's Location marker
    endif
    ShowMarker(ref, loc)
    RefreshOrderObjective()
    ShowBattle(battle, "")
EndFunction

; No battle yet: the armies on the march, the marker on the first one.
Function ShowMarches()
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
    if kind == ORDER_LIBERATE
        ShowMarker(NodeRef(goal), NodeLocation(goal))
    elseif kind == ORDER_POST
        ShowMarker(PlaceOrderMarker(DPLC:Plugin.NodePosition(goal)), NodeLocation(goal))
    elseif goal != ""
        int zone = DPLC:Plugin.FindZone(goal)
        ShowMarker(PlaceOrderMarker(ZoneTargetPoint(zone)), ZoneNameLocation(zone))
    endif
    Debug.MessageBox(text)
EndFunction

Function ShowBattle(int aiBattle, string asNote)
    string text = "BATTLE " + (OrderBattleIndex + 1) + " of " + DPLC:Plugin.BattleIds().Length + "\n"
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
    text += "New plan: " + DPLC:Plugin.PlanName(OrderBattlePlan) + "\n"
    text += DPLC:Plugin.PlanBlurb(OrderBattlePlan) + "\n"
    text += "Commander: " + CommanderName() + "\n"
    text += "Reserve: " + (DPLC:Plugin.Manpower() as int) + " Minutemen"
    if asNote != ""
        text += "\n" + asNote
    endif
    Debug.MessageBox(text)
EndFunction

Function HoloNextBattlePlan()
    OrderBattlePlan = (OrderBattlePlan + 1) % PLAN_COUNT
    int battle = OrderBattle()
    if battle <= 0
        Debug.MessageBox("C.H.A.S.E.: no battle under way.")
        return
    endif
    ShowBattle(battle, "")
EndFunction

Function HoloSendBattlePlan()
    int battle = OrderBattle()
    string note = SendBattlePlan(battle, OrderBattlePlan)
    if note == ""
        Debug.MessageBox("C.H.A.S.E.: no battle under way.")
        return
    endif
    ShowBattle(battle, note)
EndFunction

Function HoloRetreat()
    int battle = OrderBattle()
    string note = SendRetreat(battle)
    if note == ""
        Debug.MessageBox("C.H.A.S.E.: no battle under way.")
        return
    endif
    ShowBattle(battle, note)
EndFunction

; Recruits per day follow the settlements the player owns and Minutemen progress.
Function UpdateRecruitment()
    ; Owned settlements also feed troops nearby (supply, round 5), and defend
    ; themselves with their Defense rating and settlers when attacked.
    string[] owned = new string[0]
    int count = DPLC:Plugin.DestinationCount("")  ; "" = every settlement node
    int i = 0
    while i < count
        string node = DPLC:Plugin.DestinationAt("", i)
        WorkshopScript ws = NodeRef(node) as WorkshopScript
        if ws && ws.OwnedByPlayer
            owned.Add(node)
            WorkshopParentScript wp = ws.WorkshopParent
            if wp
                float defense = ws.GetValue(wp.WorkshopRatings[wp.WorkshopRatingSafety].resourceValue)
                float settlers = ws.GetValue(wp.WorkshopRatings[wp.WorkshopRatingPopulation].resourceValue)
                DPLC:Plugin.SetSettlementDefense(node, defense, settlers)
                DPLC:Plugin.SetSettlementHappiness(node, ws.GetValue(wp.WorkshopRatings[wp.WorkshopRatingHappiness].resourceValue))
            endif
        endif
        i += 1
    endwhile
    DPLC:Plugin.SetOwnedSettlements(owned)

    int settlements = 0
    float bonus = 0.0
    if IsGeneral()
        settlements = owned.Length
        if QuestDone(MIN03_OLD_GUNS)
            bonus += 0.5
        endif
        if QuestDone(MINDEFENDCASTLE_DEFEND_THE_CASTLE)
            bonus += 0.5
        endif
    endif
    DPLC:Plugin.SetRecruitment(settlements, bonus)
    DPLC:Plugin.SetSynthProduction(QuestDone(INST308_NUCLEAR_FAMILY) && !InstituteDestroyed())
    DPLC:Plugin.SetArtillery(QuestDone(MIN03_OLD_GUNS))
    UpdateShells()
    UpdateFactions()
EndFunction

; ---------------------------------------------------------------- quest factions
; Read only, from quests and faction hostility.
int STANDING_ABSENT = 0 Const
int STANDING_FRIENDLY = 1 Const
int STANDING_NEUTRAL = 2 Const
int STANDING_HOSTILE = 3 Const
int STANDING_DESTROYED = 4 Const
int BOS_FACTION = 0x0005DE41 Const
int RAILROAD_FACTION = 0x000994F6 Const
int INSTITUTE_FACTION = 0x0005E558 Const
int BOS201_SHADOW_OF_STEEL = 0x0002BF21 Const      ; the Prydwen arrives
int RR101_ROAD_TO_FREEDOM = 0x000459D2 Const       ; the player finds the Railroad
int INST306_END_OF_THE_LINE = 0x000AC7B3 Const     ; Institute destroys the Railroad
int BOSM04_A_LOOSE_END = 0x000ADCE5 Const          ; Brotherhood destroys the Railroad
int INST307_AIRSHIP_DOWN = 0x000BACFF Const        ; Prydwen destroyed (Institute)
int RR303_ROCKETS_RED_GLARE = 0x00043275 Const     ; Prydwen destroyed (Railroad)
int MQ207_INSTITUTIONALIZED = 0x000229EC Const     ; the player reaches the Institute
int MQ302BOS_NUCLEAR_OPTION = 0x0010C64B Const     ; Institute destroyed
int MQ302MIN_NUCLEAR_OPTION = 0x0010C64A Const
int MQ302RR_NUCLEAR_OPTION = 0x0010C64C Const

Function UpdateFactions()
    int bos = STANDING_ABSENT
    if QuestDone(INST307_AIRSHIP_DOWN) || QuestDone(RR303_ROCKETS_RED_GLARE)
        bos = STANDING_DESTROYED
    elseif QuestStarted(BOS201_SHADOW_OF_STEEL)
        bos = Standing(BOS_FACTION)
    endif
    DPLC:Plugin.SetFactionStanding("brotherhood", bos)

    int railroad = STANDING_ABSENT
    if QuestDone(INST306_END_OF_THE_LINE) || QuestDone(BOSM04_A_LOOSE_END)
        railroad = STANDING_DESTROYED
    elseif QuestDone(RR101_ROAD_TO_FREEDOM)
        railroad = Standing(RAILROAD_FACTION)
    endif
    DPLC:Plugin.SetFactionStanding("railroad", railroad)

    ; The Institute counts once the player has been there (Institutionalized): no
    ; synth raids on a new player who has never heard of it.
    int institute = STANDING_ABSENT
    if InstituteDestroyed()
        institute = STANDING_DESTROYED
    elseif QuestDone(MQ207_INSTITUTIONALIZED)
        institute = Standing(INSTITUTE_FACTION)
    endif
    DPLC:Plugin.SetFactionStanding("institute", institute)
EndFunction

bool Function InstituteDestroyed()
    return QuestDone(MQ302BOS_NUCLEAR_OPTION) || QuestDone(MQ302MIN_NUCLEAR_OPTION) || QuestDone(MQ302RR_NUCLEAR_OPTION)
EndFunction

; Hostile if the faction is the player's enemy, friendly if he is a member.
int Function Standing(int aiFaction)
    Faction f = Game.GetFormFromFile(aiFaction, "Fallout4.esm") as Faction
    if !f
        return STANDING_ABSENT
    elseif f.IsPlayerEnemy()
        return STANDING_HOSTILE
    elseif Me().IsInFaction(f)
        return STANDING_FRIENDLY
    endif
    return STANDING_NEUTRAL
EndFunction

bool Function QuestStarted(int aiFormID)
    Quest q = Game.GetFormFromFile(aiFormID, "Fallout4.esm") as Quest
    return q && (q.IsRunning() || q.IsCompleted())
EndFunction

bool Function IsGeneral()
    Quest q = Game.GetFormFromFile(MIN02_TAKING_INDEPENDENCE, "Fallout4.esm") as Quest
    return q && q.GetStageDone(MIN02_GENERAL_STAGE)
EndFunction

bool Function QuestDone(int aiFormID)
    Quest q = Game.GetFormFromFile(aiFormID, "Fallout4.esm") as Quest
    return q && q.IsCompleted()
EndFunction

; The lair whose roads.json "location" is akLoc, or "". Only lairs are checked.
string Function LairAtLocation(Location akLoc)
    int count = DPLC:Plugin.LairCount()
    int i = 0
    while i < count
        string lair = DPLC:Plugin.LairAt(i)
        if NodeLocation(lair) == akLoc
            return lair
        endif
        i += 1
    endwhile
    return ""
EndFunction


; Item lists come from the DLL as form ids (packing Forms there crashed the game,
; 2026-11-12); the game's own lookup turns them into Forms. A missing form stays None.
Form[] Function FormsOf(int[] aiIDs)
    Form[] out = new Form[0]
    int k = 0
    while k < aiIDs.Length
        out.Add(Game.GetForm(aiIDs[k]))
        k += 1
    endwhile
    return out
EndFunction

; ---------------------------------------------------------------- cargo on the road
; Creatures carry nothing off: what a convoy beaten by ghouls, mirelurks or a
; deathclaw carried waits where it fell. When the player comes near, it is put in a
; bag on the ground there (the bag goes when the cell unloads).
float RoadLootRadius = 2500.0 Const
ObjectReference RoadLootCursor

Function CheckRoadLoot()
    Actor player = Me()
    if !TickOutdoors
        return
    endif
    float[] at = DPLC:Plugin.RoadLootNear(TickX, TickY, RoadLootRadius)
    if at.Length < 2
        return
    endif
    Form bagForm = Game.GetFormFromFile(0x0000000E, "Fallout4.esm")  ; LootBag
    RoadLootCursor = SetMarker(RoadLootCursor)
    if !bagForm || !RoadLootCursor
        return
    endif
    RoadLootCursor.SetPosition(at[0], at[1], TickZ)
    RoadLootCursor.MoveToNearestNavmeshLocation()
    Form[] items = FormsOf(DPLC:Plugin.TakeRoadLootIDs(at[0], at[1], 50.0))
    int[] counts = DPLC:Plugin.LastLootCounts()
    ObjectReference bag = RoadLootCursor.PlaceAtMe(bagForm, 1, false, false, true)
    int i = 0
    while bag && i < items.Length && i < counts.Length
        if items[i] && counts[i] > 0
            bag.AddItem(items[i], counts[i], true)
        endif
        i += 1
    endwhile
    Debug.Notification("C.H.A.S.E.: the lost convoy's cargo is near.")
EndFunction

; ---------------------------------------------------------------- raided gear

; When the player approaches a lair holding stolen cargo, its residents pick up
; the actual weapons and armor. The rest goes into the lair's boss container.
Function CheckLairs()
    Actor player = Me()
    string lair = DPLC:Plugin.LairWithLootNear(TickX, TickY, LairScanRadius)
    if lair == ""
        return
    endif
    ObjectReference chest = NodeRef(lair)
    if !chest || !chest.Is3DLoaded()
        return  ; wait until the cell is actually loaded
    endif

    Form[] items = FormsOf(DPLC:Plugin.TakeLootItemIDs(lair))
    int[] counts = DPLC:Plugin.LastLootCounts()

    ObjectReference[] found = chest.FindAllReferencesWithKeyword(ActorTypeHuman, 3000.0)
    ObjectReference[] mutants = chest.FindAllReferencesWithKeyword(ActorTypeSuperMutant, 3000.0)
    int m = 0
    while m < mutants.Length
        found.Add(mutants[m])
        m += 1
    endwhile

    Actor[] residents = new Actor[0]
    int r = 0
    while r < found.Length
        Actor a = found[r] as Actor
        if a && !a.IsDead() && a.IsHostileToActor(player)
            residents.Add(a)
        endif
        r += 1
    endwhile

    int next = 0
    int i = 0
    while i < items.Length && i < counts.Length
        Form item = items[i]
        int left = counts[i]
        if item && left > 0
            bool wearable = (item as Weapon) || (item as Armor)
            while wearable && left > 0 && residents.Length > 0 && next < residents.Length * 2
                Actor who = residents[next % residents.Length]
                who.AddItem(item, 1, true)
                who.EquipItem(item, false, true)
                left -= 1
                next += 1
            endwhile
            if left > 0
                chest.AddItem(item, left, true)
            endif
        endif
        i += 1
    endwhile
    if residents.Length > 0
        Debug.Notification("They're using your stolen gear.")
    endif
EndFunction

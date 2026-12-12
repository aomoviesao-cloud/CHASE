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
    float Property SOS_SPAWN_DIST = 6500.0 AutoReadOnly  ; an ambush is set up in 3D this far out (before he sees it)
    float Property SOS_WALK_ON = 2500.0 AutoReadOnly     ; a saved convoy walks on this far, then goes unseen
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
int Property TickTimer = 1 AutoReadOnly
int Property WorldAnchorID = 0x000250FE AutoReadOnly  ; SanctuaryWorkshopREF, persistent, in the Commonwealth
int Property TimeScaleID = 0x0000003A AutoReadOnly  ; GLOB TimeScale
int Property DEST_SLOT_FIRST_ALIAS = 1 AutoReadOnly  ; see "crate menus" below
int Property DEST_SLOTS = 9 AutoReadOnly
int Property DEST_CHOSEN_ALIAS = 10 AutoReadOnly

; Bump whenever DPLC.esp changes this quest's aliases, objectives or stages. A running
; quest never picks those up, so an older save restarts the quest once on load
; (the simulation itself lives in DPLC.dll and the co-save and is not touched).
int Property QUEST_VERSION = 14 AutoReadOnly  ; 14: CK part Y (Marchers 27 with DPLC_March); 13: CK part V (AgentBody 26 with DPLC_AgentLive, objective 60); 12: CK part U (PostWatch 25 with DPLC_PostWatch; DPLC_PostSleep; linked-ref locations); 11: CK part T (PostGuards 24 with DPLC_PostSandbox); 10: CK part S (InsideSquad 23 with DPLC_FollowPlayerInside); 9: CK part Q (Fleeing 22 with DPLC_RunOff); 8: CK part P (DPLC_CheckpointMenu property); 7: CK part M (BarricadeSpot 20, Barricaders 21 with DPLC_HoldBarricade); 6: CK parts J-L (GarrisonMenu property, ArmyMarker1-3 (17-19), objective 50); 2: DestSlot1..9, DestChosen; 3: WarSector (ID 11); 4: OccupiedWorkshops, DefendTarget, DefendLocation (12-14), objectives 20, 30; 5: OrderTarget, OrderLocation (15-16), objective 40
int RunningVersion = 0  ; QUEST_VERSION this save's running quest was started with
; Both ask the game on its main thread, a frame's wait each: weather, daylight and the radio
; change slowly (every 6 ticks), captured flags every 3 ticks or when the place changes.
int EnvTicks = 0
int FlagTicks = 0
int FlagLocSeq = -1
int CrewTicks = 0
int CrewLocSeq = -1

int Property EVENT_AMBUSH = 1 AutoReadOnly
int Property EVENT_REPELLED = 2 AutoReadOnly
int Property EVENT_RAIDED = 3 AutoReadOnly
int Property EVENT_DELIVERED = 4 AutoReadOnly
int Property EVENT_CANCELLED = 5 AutoReadOnly
int Property EVENT_ZONE_TAKEN = 7 AutoReadOnly
int Property EVENT_ZONE_ATTACKED = 8 AutoReadOnly
int Property EVENT_ZONE_HELD = 9 AutoReadOnly
int Property EVENT_ZONE_LOST = 10 AutoReadOnly
int Property EVENT_CHECKPOINT_LOST = 11 AutoReadOnly
int Property EVENT_BATTLE_STARTED = 12 AutoReadOnly
int Property EVENT_BATTLE_REPORT = 13 AutoReadOnly
int Property EVENT_BATTLE_ENDED = 14 AutoReadOnly
int Property EVENT_COMMANDER_WOUNDED = 15 AutoReadOnly
int Property EVENT_SETTLEMENT_ATTACKED = 16 AutoReadOnly
int Property EVENT_SETTLEMENT_HELD = 17 AutoReadOnly
int Property EVENT_SETTLEMENT_OCCUPIED = 18 AutoReadOnly
int Property EVENT_SETTLEMENT_LIBERATED = 19 AutoReadOnly
int Property EVENT_SETTLEMENT_UPRISING = 20 AutoReadOnly
int Property EVENT_UPRISING_CRUSHED = 21 AutoReadOnly
int Property EVENT_ARTILLERY_FIRED = 22 AutoReadOnly
int Property EVENT_CHECKPOINT_MOTHBALLED = 23 AutoReadOnly
int Property EVENT_CHECKPOINT_REMANNED = 24 AutoReadOnly
int Property EVENT_CHECKPOINT_BUILDING = 25 AutoReadOnly
int Property EVENT_CHECKPOINT_BUILT = 26 AutoReadOnly
; A gun shell is this much steel at the artillery node's workbench (The Castle).
int Property SHELL_STEEL = 5 AutoReadOnly
int Property STEEL_ID = 0x000731A4 AutoReadOnly
int Property BATTLE_SETTLEMENT_DEFENSE = 5 AutoReadOnly
int Property BATTLE_LIBERATION = 6 AutoReadOnly
int Property BATTLE_UPRISING = 7 AutoReadOnly
int Property BATTLE_POST_ASSAULT = 8 AutoReadOnly
int Property BATTLE_DIVERSION = 9 AutoReadOnly
; Enemy checkpoints and feints (v14).
int Property EVENT_ENEMY_POST_BUILT = 27 AutoReadOnly
int Property EVENT_ENEMY_POST_GONE = 28 AutoReadOnly
int Property EVENT_CHECKPOINT_CAPTURED = 29 AutoReadOnly
int Property EVENT_CHECKPOINT_SCUTTLED = 30 AutoReadOnly
int Property EVENT_DIVERSION_DRAWN = 31 AutoReadOnly
int Property EVENT_ZONE_REINFESTED = 32 AutoReadOnly
int Property EVENT_MARCH_ARRIVED = 33 AutoReadOnly
int Property EVENT_SOLDIER_PROMOTED = 34 AutoReadOnly  ; war layer 2 (2026-11-11)
int Property EVENT_SOLDIER_FELL = 35 AutoReadOnly
int Property EVENT_SPY_REPORT = 36 AutoReadOnly
int Property EVENT_SPY_CAUGHT = 37 AutoReadOnly
int Property EVENT_ENEMY_SPY_CAUGHT = 38 AutoReadOnly
int Property EVENT_DAILY_REPORT = 39 AutoReadOnly
int Property EVENT_FRONT_ORDER = 40 AutoReadOnly
int Property EVENT_ENEMY_RELIEF = 41 AutoReadOnly  ; relief armies, feints (2026-11-11)
int Property EVENT_FEINT_REVEALED = 42 AutoReadOnly
int Property EVENT_SITE_GREW = 43 AutoReadOnly  ; sites (2026-11-12)
int Property EVENT_SITE_LOST = 44 AutoReadOnly
int Property EVENT_SITE_TAKEN = 45 AutoReadOnly  ; empty places taken, encirclement (2026-11-15)
int Property EVENT_ENCIRCLEMENT = 46 AutoReadOnly
int Property EVENT_LEADER_FOUND = 47 AutoReadOnly  ; agents, relief we send (2026-11-22)
int Property EVENT_OUR_RELIEF = 48 AutoReadOnly
int Property EVENT_ENEMY_REGROUP = 49 AutoReadOnly  ; survivors gather to plan a counterattack (2026-11-22)
int Property EVENT_POST_MANNED = 50 AutoReadOnly  ; our men reached a post we took empty (2026-11-24)
int Property EVENT_POST_RETAKEN = 51 AutoReadOnly  ; nobody of ours there in time: they took it back
; From here on (garrison moves, restoration, materials, tolls...) the DLL logs them and the
; scripts have nothing to do: skipped at once (2026-12-04: a hundred of them after a fast
; travel cost seconds of the tick).
int Property EVENT_LOG_ONLY_FROM = 52 AutoReadOnly

int Property WAR_SECTOR_ALIAS = 11 AutoReadOnly  ; location alias the attack menu prints
int Property OCCUPIED_ALIAS = 12 AutoReadOnly  ; ref collection: workshops of occupied settlements
int Property DEFEND_TARGET_ALIAS = 13 AutoReadOnly  ; workshop of the settlement the player defends
int Property DEFEND_LOCATION_ALIAS = 14 AutoReadOnly  ; its name in "Defend <Alias=DefendLocation>"
int Property ORDER_TARGET_ALIAS = 15 AutoReadOnly  ; holotape: the chosen target's marker (CK part C)
int Property ORDER_LOCATION_ALIAS = 16 AutoReadOnly  ; its name in "<Alias=OrderLocation>"
int Property LIBERATE_OBJECTIVE = 20 AutoReadOnly
int Property DEFEND_OBJECTIVE = 30 AutoReadOnly
int Property ORDER_OBJECTIVE = 40 AutoReadOnly
int Property AGENT_BODY_ALIAS = 26 AutoReadOnly  ; AgentBody (CK part V): our agent's package (DPLC_AgentLive)
int Property AGENT_OBJECTIVE = 60 AutoReadOnly  ; the marker on our agent (Agents tab switch)
int Property ARMY_MARKER_FIRST_ALIAS = 17 AutoReadOnly  ; ArmyMarker1..3 (17-19, CK part L)
int Property ARMY_MARKER_COUNT = 3 AutoReadOnly
int Property ARMY_OBJECTIVE = 50 AutoReadOnly  ; "Our army on the march" (CK part L)
float Property ARMY_MARKER_NEAR = 10000.0 AutoReadOnly  ; no army marker this close to the player
int Property RECRUIT_EVERY_TICKS = 12 AutoReadOnly
int TicksToRecruit = 0
float LastTickGameTime = 0.0  ; game days at the last tick
; Vanilla Minutemen quests (read only): recruiting starts when the player is General,
; checked the way the game itself does (QF_RR01: "Min02.GetStageDone(1000) ; PC is
; general of Minutemen", end of Taking Independence); later milestones add half each.
; IDs checked against the quest names in Fallout4.esm + its strings file.
int Property MIN02_TAKING_INDEPENDENCE = 0x0003A457 AutoReadOnly
int Property MIN02_GENERAL_STAGE = 1000 AutoReadOnly
int Property MIN03_OLD_GUNS = 0x000AA778 AutoReadOnly
int Property MINDEFENDCASTLE_DEFEND_THE_CASTLE = 0x000BDB04 AutoReadOnly
int Property INST308_NUCLEAR_FAMILY = 0x000BAD00 AutoReadOnly  ; the player becomes Director

; The one ambush currently marked on the map (Phase 1 tracks the latest SOS).
ObjectReference SOSMarker  ; placed at the first SOS, then moved for every later one
int ActiveSOS = 0
int Property PSOSFlareConvoy = 0 Auto Hidden
ObjectReference Property PDistressFlareVisual Auto Hidden
float Property PDistressFlareUntil = 0.0 Auto Hidden
string ActiveSOSFaction = ""
bool ActiveSOSGlowing = false  ; a Glowing One leads the creatures
bool ActiveSOSMarch = false    ; the convoy is an army on the march: soldiers, no Brahmin
bool ActiveSOSEngaged = false
Actor[] SpawnedAttackers
Actor[] SpawnedConvoy

; ---------------------------------------------------------------- startup



; Stop and start this quest so it gets the aliases and objectives of the new DPLC.esp.
; Script variables (the active SOS, spawned actors) survive the restart.

; The war map shows the places the Pip-Boy shows (seen in game 2026-11-14: the Prydwen
; and the Institute after they were destroyed, three USS Constitutions, places never
; found), and those the game has cleared as nobody's. Their map markers and Locations
; are looked over in a thread of its own after a load and when the map page opens;
; until then all are shown, as their own people hold them.
bool ScanningMarkers = false
float LastMarkerScan = -1000.0


; ---------------------------------------------------------------- events

int SiteNotes = 0  ; site notices this tick

; ---------------------------------------------------------------- crate menus
; Location aliases on this quest, by alias ID (creation order after SOSTarget = 0):
; DestSlot1..DestSlot9 = 1..9, DestChosen = 10. The convoy crate's menus print them
; with <Alias=DestSlotN> / <Alias=DestChosen>, so the list follows roads.json (and
; later, which settlements are still held) with no Creation Kit change. Messages
; read the quest's stored alias text, so every fill also calls SetAliasText.

; Fills the destination slots for a crate standing in asOrigin; returns how many
; settlements are listed (at most DEST_SLOTS).

; ---------------------------------------------------------------- SOS


; ---------------------------------------------------------------- armies on the march in 3D
; An army near the player (MARCH_SHOW) is seen on the road: up to MARCH_MAX of its
; Minutemen walk toward the next crossroads on its route (PathToReference, started
; without waiting). Deleted when he is far (MARCH_HIDE), when it is ambushed (the SOS
; fight has its own) and when it arrives (the battle has its own).
float Property MARCH_SHOW = 5000.0 AutoReadOnly
float Property MARCH_HIDE = 8000.0 AutoReadOnly
int Property MARCH_MAX = 8 AutoReadOnly
; Seen 2026-12-04 (testers): a column met on the road stood still. A path to a crossroads
; thousands of units off (often outside the loaded cells) fails at once and nothing asked
; again. Each leg is now at most MARCH_LEG ahead of the lead man, from where he stands,
; and a column that has not moved MARCH_STALL_MOVE since the last tick is asked again.
float Property CREW_REACH = 3500.0 AutoReadOnly  ; a place being restored within this: its crew is out
int Property CREW_MAX = 3 AutoReadOnly  ; men at work at once (the foreman and a sweeper besides)
float Property MARCH_LEG = 1800.0 AutoReadOnly
float Property MARCH_STALL_MOVE = 120.0 AutoReadOnly
; Seen 2026-12-06: the column ran with no guns in hand (the run-off package, CK part Q) and
; stood at the end of each leg until the next tick. Now the next leg is given while the lead
; man is still MARCH_RELEG from the end of this one (no halt), and with CK part Y the men walk
; on their own march package: weapons in hand, at a walk, and they fight when shot at, then
; walk on (the game's combat takes over a normal package). Without part Y: the run-off package
; with weapons drawn at a slower pace.
float Property MARCH_RELEG = 900.0 AutoReadOnly
int Property MARCH_ALIAS = 27 AutoReadOnly  ; Marchers (CK part Y): ref collection with DPLC_March
int Property MARCH_PACKAGE_ID = 0x0000CDAA AutoReadOnly  ; DPLC_March, local FormID in DPLC.esp
int Property MARCH_SPEED = 0 AutoReadOnly  ; its preferred speed, set at each load: 0 walk, 1 jog, 2 run, 3 fast walk
float Property MARCH_RUNOFF_SPEED = 70.0 AutoReadOnly  ; SpeedMult on the run-off package (no part Y)
int VisibleMarch = 0
Actor[] Marchers
Actor[] HandOver   ; the column that just arrived, waiting to join the 3D battle
ObjectReference MarchGoal
float MarchGoalX = 0.0
float MarchGoalY = 0.0
float Property HELD_SHOW = 4000.0 AutoReadOnly
float Property HELD_HIDE = 7500.0 AutoReadOnly  ; outposts stand up to 2500 from the centre
int Property HELD_MAX = 10 AutoReadOnly
int Property HELD_POSTS = 4 AutoReadOnly
int Property HELD_PER_POST = 3 AutoReadOnly
float Property HELD_SNAP_MAX = 400.0 AutoReadOnly  ; an outpost spot that snaps farther than this is over water
float Property HELD_POST_GAP = 900.0 AutoReadOnly  ; outposts at least this far apart (and from the camp)
int HeldShown = -1
Actor[] HeldMen
ObjectReference[] HeldCamp
ObjectReference HeldAnchor
float HeldX = 0.0
float HeldY = 0.0

; ---------------------------------------------------------------- battles in 3D
; An army that arrived fights in 3D when the player is
; there. While he is near (BATTLE3D_TAKE) an assault, raid, attack on a post or feint
; is taken out of the rounds: our Minutemen come in from his side, the enemy stands at
; the target (up to BATTLE3D_MAX each, the losses scaled to the real numbers), both
; sides with morale in 3D. All of theirs dead or run = won; all of ours = lost (or
; routed); walking away (BATTLE3D_LEAVE) hands the rest back to the rounds.
float Property BATTLE3D_TAKE = 6000.0 AutoReadOnly  ; 4500 until 2026-12-04: the fight starts before he is on it
float Property SPAWN_CLEAR = 1400.0 AutoReadOnly  ; none of our men placed nearer the player than this
int Property FALLEN_MAX = 3 AutoReadOnly  ; bodies laid per side for the rounds fought before he came
float Property BATTLE3D_LEAVE = 8000.0 AutoReadOnly
int Property BATTLE3D_MAX = 9 AutoReadOnly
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
int Property PLAN_FRONTAL = 0 AutoReadOnly
int Property PLAN_FLANK = 1 AutoReadOnly
int Property PLAN_ENCIRCLE = 2 AutoReadOnly
int Property PLAN_AMBUSH = 3 AutoReadOnly
int Property PLAN_HITRUN = 4 AutoReadOnly
int Property PLAN_FEINT = 5 AutoReadOnly
int Property PLAN_NIGHT = 6 AutoReadOnly
int Property PLAN_SIEGE = 8 AutoReadOnly
float Property FLANK_DELAY = 30.0 AutoReadOnly
float Property AMBUSH_SPRING = 20.0 AutoReadOnly
float Property HITRUN_TIME = 60.0 AutoReadOnly
float Property FEINT_BACK = 20.0 AutoReadOnly
float Property FEINT_TURN = 40.0 AutoReadOnly  ; at the latest; sooner when the chasers reach the second line
float Property FEINT_RUN = 5200.0 AutoReadOnly  ; how far out the feint falls back (the second line waits at 2800-3300)
float Property SIEGE_SALLY = 60.0 AutoReadOnly
int Battle3DPlan = 0
int Battle3DShells = 0  ; Barrage: shells still to fall before our men go in
bool Battle3DReady = false
int Battle3DPhase = 0
float Battle3DStartTime = 0.0
float Battle3DLastSally = 0.0
Actor[] Reserve3D   ; held back: the flank group, the feint's second line
float Property LIE_LOW_SHOW = 4500.0 AutoReadOnly  ; = BATTLE3D_TAKE: whoever sees them is near enough for the fight
float Property LIE_LOW_HIDE = 7000.0 AutoReadOnly
float Property LIE_LOW_DIST = 2000.0 AutoReadOnly
float Property LIE_LOW_GO_IN = 2500.0 AutoReadOnly  ; the player fighting this close to the target
int LyingLowBattle = 0
float LyingLowX = 0.0
float LyingLowY = 0.0
Actor[] LyingLowMen
ObjectReference LyingLowAnchor
float Battle3DOursShown = 0.0
float Battle3DEnemyShown = 0.0
int Battle3DLeft = 0  ; the battle our men pulled out of (not taken into 3D again)
int Property SPAWN_CAREFUL = 3 AutoReadOnly
int CloseInTicks = 0

; ---------------------------------------------------------------- running off (2026-11-14)
; Seen in game 2026-11-14: men breaking or falling back took long to get away, ours
; and theirs. A walk order (PathToReference) loses to the game's combat AI: it pulls
; them back into the fight until the next tick gives the order again. With CK part Q
; the ref collection alias Fleeing (ID 22) holds them on a package that runs to their
; linked reference and ignores combat (its combat override list holds it there too);
; without it, the old walk orders. Either way they run faster (SpeedMult).
int Property FLEEING_ALIAS = 22 AutoReadOnly
float Property FLEE_SPEED = 135.0 AutoReadOnly
RefCollectionAlias CrowdCache
Actor[] Runners
ObjectReference[] RunnerGoals
int TidyTicks = 0
ActorValue SpeedMultCache

ObjectReference FallBackGoal
float Property WITHDRAW_MAX = 90.0 AutoReadOnly
float Property WITHDRAW_SPEED = 115.0 AutoReadOnly
int Property WITHDRAW_FIRE = 0 AutoReadOnly  ; every n-th tick let go to fire back; 0 never
float Property RETREAT_DISTANCE = 9000.0 AutoReadOnly  ; from the fight, toward our side (off the field)
Actor[] Withdrawing
Actor[] WithdrawDone  ; there or dead (from the threads), taken off the list each tick
ObjectReference WithdrawGoal
float WithdrawSince = 0.0
int WithdrawTicks = 0
ObjectReference[] FallBackGoals  ; markers placed by FallBack, deleted at the next battle or load
float Property LINGER_FAR = 4000.0 AutoReadOnly
float Property LINGER_SEEN = 30.0 AutoReadOnly
float Property LINGER_MAX = 300.0 AutoReadOnly
Actor[] Lingering
float[] LingerSince
int Property LINGER_PER_TICK = 4 AutoReadOnly
int LingerCursor = -1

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
float Property FLED_DISTANCE = 3000.0 AutoReadOnly
float Property ESCORT_BREAK_MORALE = 40.0 AutoReadOnly
float Property CAPTIVE_RANGE = 5000.0 AutoReadOnly  ; the whole of a sector like Mass Bay (radius 5000)
Actor[] CaptivesOurs     ; spawned by the mod
Actor[] CaptivesVanilla  ; the game's own
bool CaptivesReady = false
Faction CaptivesFaction  ; the game's faction that the game's own captives leave
ObjectReference CaptivesAt
float Property FLEE_GIVE_UP = 20.0 AutoReadOnly  ; 45 until 2026-11-14 (seen in play: they took too long to get away)
float Property FLEE_FORCE = 60.0 AutoReadOnly  ; 120 until 2026-11-14
int Property FLEE_SOS = 0 AutoReadOnly
int Property FLEE_ESCORT = 1 AutoReadOnly
int Property FLEE_DEFENSE = 2 AutoReadOnly
int Property FLEE_OCCUPIERS = 3 AutoReadOnly
int Property FLEE_ENEMY3D = 4 AutoReadOnly
int Property FLEE_OURS3D = 5 AutoReadOnly
ObjectReference[] FleeGoals
float[] FleeSince
bool[] FleeOrderly  ; by slot: the group falls back in order (Gunners)
float Property CORNERED = 1500.0 AutoReadOnly  ; an orderly one closer than this to the player stands and fights

bool SOSBroken = false
bool SOSEscortBroken = false
bool SOSWaveCalled = false
int SOSWave2 = 0
Actor[] EscortActors
int[] EscortConvoys
string[] EscortHomes
float Property SETTLER_ESCAPE_CHANCE = 0.3 AutoReadOnly

; ---------------------------------------------------------------- war layer
; Leaving a lair the player cleared himself (the game marks it cleared) makes its
; sector no man's land: nobody holds it. An assault order takes it without a fight;
; left alone, the game respawns the old owner there (CheckVacantLairs). Finding a lair
; we hold respawned (no longer cleared) is the enemy's counterattack.
int ClearedScanAt = 0
int Property CLEARED_SCAN_PER_MINUTE = 8 AutoReadOnly
int AreaZone = -1
bool AreaSeen = false
bool[] VacantAway
int ReportEveryRounds = 3
int Property BATTLE_RAID = 2 AutoReadOnly
float Property RAID_OFFER_DAYS = 0.25 AutoReadOnly  ; 6 game hours
int LastRaidZone = -1
float LastRaidDay = 0.0
float LastRaidMen = 0.0
int Property REPRISAL_MIN = 1 AutoReadOnly
int Property REPRISAL_MAX = 2 AutoReadOnly
string DefendNode = ""
Actor[] DefendAttackers
bool DefendEngaged = false
int Property ATTACKERS_MIN = 3 AutoReadOnly
int Property ATTACKERS_MAX = 8 AutoReadOnly
Location DefendScanAt = None
bool DefendRescan = true
bool DefendDiagDone = false
int DefendBattle = 0         ; the battle in rounds taken into 3D, 0 for an attack not yet due
float DefendBattleEnemy = 0.0
bool DefendBroken = false
; a held sector defended by the player in 3D (an attack that reached the place where he is)
bool ZoneDefendOn = false
int ZoneDefendZone = -1
Actor[] ZoneDefendAttackers
bool ZoneDefendBroken = false
int ZoneDefendCalled = -1
bool DefendWaveCalled = false
int DefendWave2 = 0
string OccupiedNode = ""
Actor[] OccupierActors
bool OccupyBroken = false  ; the occupiers lost their nerve (morale in 3D)
int Property OCCUPIERS_MIN = 3 AutoReadOnly
int Property OCCUPIERS_MAX = 8 AutoReadOnly
Actor[] CaptiveSettlers
Actor[] TurretsOff     ; unconscious
Actor[] TurretsHidden  ; disabled (SetUnconscious refused)
bool BreakoutRolled = false
bool BarricadeTried = false  ; the barricade went up (or was tried) in this fight
float Property BREAKOUT_BASE = 0.3 AutoReadOnly
float Property BREAKOUT_MINUTEMEN = 0.25 AutoReadOnly
float Property ALLY_RADIUS = 4000.0 AutoReadOnly
int Property MINUTEMEN_FACTION = 0x00068043 AutoReadOnly  ; MinutemenFaction, Fallout4.esm
int Property LIBERATORS_MAX = 6 AutoReadOnly
Actor[] OccupyAllies
ObjectReference OccupyBench  ; the fight's workbench, location and enemy, found once
Location OccupyLoc
string OccupyEnemy = ""
int OccupyTicks = 0
float Property OCCUPIED_NEAR = 2500.0 AutoReadOnly  ; this close to an occupied workbench starts its fight
float OccupyX = 0.0
float OccupyY = 0.0
string OccupyWaitLogged = ""
Actor[] Barricaders  ; settlers fighting from the barricade (uprising or break-out)
string SweepActive = ""        ; lair whose sweep has killed someone, "" if none
float SweepLastKillDay = 0.0
float Property SWEEP_DONE_DAYS = 1.0 AutoReadOnly
int Property SWEEP_KILLS_PER_TICK = 3 AutoReadOnly  ; a sweep kills a few a tick (many ragdolls at once crashed Havok)
bool SweepDiagDone = false     ; one diagnostic line per load (reset in Boot)
int SweepTicks = 0
float Property LAIR_SWEEP_REACH = 4000.0 AutoReadOnly
float[] ZoneSweepLastKill  ; by zone index, game day of the last kill (0 = not started)
float Property ZONE_SWEEP_NEAR = 3000.0 AutoReadOnly  ; the sweep is counted done only this close (it saw the place)
float Property ZONE_SWEEP_LOADED = 12000.0 AutoReadOnly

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
int Property PLAN_COUNT = 9 AutoReadOnly
bool HolotapeGiven = false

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
string Property WINDOW_MENU = "DPLCMenu" AutoReadOnly
int Property WINDOW_TIMER = 3 AutoReadOnly  ; polls for the Pip-Boy to close
int Property WINDOW_CHECK_TIMER = 4 AutoReadOnly  ; did the window load?
float Property WINDOW_WAIT = 6.0 AutoReadOnly  ; the window says "ready" within about a second (30 frames)
int Property WINDOW_ORDER = 0 AutoReadOnly
int Property WINDOW_BATTLES = 1 AutoReadOnly
int Property WINDOW_MAP = 2 AutoReadOnly
; the window's other tabs (2026-11-21: everything the holotape did, in the window)
int Property WINDOW_GARRISONS = 3 AutoReadOnly
int Property WINDOW_POSTS = 4 AutoReadOnly
int Property WINDOW_COMMAND = 5 AutoReadOnly
int Property WINDOW_REPORTS = 6 AutoReadOnly
int Property WINDOW_AGENTS = 7 AutoReadOnly  ; DPLC:Agents (2026-11-22)
int Property WINDOW_RELIEF = 8 AutoReadOnly
int Property WINDOW_SOLDIERS = 9 AutoReadOnly  ; DPLC:Soldiers (2026-11-22)
int Property WINDOW_PLACES = 10 AutoReadOnly  ; DPLC:PlacesPage (2026-12-04): places being put back together
int Property WINDOW_TABS = 11 AutoReadOnly
int Property PLAN_PICK_LIST = 20 AutoReadOnly  ; the window's click list for a spot picked on a place's plan (ShowPlan in the SWF)
int Property SOLDIER_RECORD_LINES = 10 AutoReadOnly  ; record lines a page in the Soldiers tab
; The Relief tab: what to help, from where, how many.
int ReliefKind = 0
string[] ReliefTargets
int ReliefTargetIndex = 0
string[] ReliefSources
int ReliefSourceIndex = 0
int ReliefMen = 5
; Leaders our agents found: marked for the player; their death weakens their sector.
Actor[] LeaderRefs
int[] LeaderZones
string[] LeaderAgents  ; parallel: the agent who found him and stays there
string[] Property PLeaderAgents
    string[] Function Get()
        return LeaderAgents
    EndFunction
    Function Set(string[] v)
        LeaderAgents = v
    EndFunction
EndProperty
int Property PReliefKind
    int Function Get()
        return ReliefKind
    EndFunction
    Function Set(int v)
        ReliefKind = v
    EndFunction
EndProperty
string[] Property PReliefTargets
    string[] Function Get()
        return ReliefTargets
    EndFunction
    Function Set(string[] v)
        ReliefTargets = v
    EndFunction
EndProperty
int Property PReliefTargetIndex
    int Function Get()
        return ReliefTargetIndex
    EndFunction
    Function Set(int v)
        ReliefTargetIndex = v
    EndFunction
EndProperty
string[] Property PReliefSources
    string[] Function Get()
        return ReliefSources
    EndFunction
    Function Set(string[] v)
        ReliefSources = v
    EndFunction
EndProperty
int Property PReliefSourceIndex
    int Function Get()
        return ReliefSourceIndex
    EndFunction
    Function Set(int v)
        ReliefSourceIndex = v
    EndFunction
EndProperty
int Property PReliefMen
    int Function Get()
        return ReliefMen
    EndFunction
    Function Set(int v)
        ReliefMen = v
    EndFunction
EndProperty
Actor[] Property PLeaderRefs
    Actor[] Function Get()
        return LeaderRefs
    EndFunction
    Function Set(Actor[] v)
        LeaderRefs = v
    EndFunction
EndProperty
int[] Property PLeaderZones
    int[] Function Get()
        return LeaderZones
    EndFunction
    Function Set(int[] v)
        LeaderZones = v
    EndFunction
EndProperty
int Property REPORT_LINES = 14 AutoReadOnly  ; lines of a report on one page
int ReportKind = 0
int ReportPage = 0
; The field commander in person in a 3D battle (Commander3D, 2026-11-21): Preston Garvey's
; and Ronnie Shaw's own references in Fallout4.esm.
int Property PRESTON_REF = 0x0001A4D7 AutoReadOnly
int Property RONNIE_REF = 0x00055EC9 AutoReadOnly
int Property CURRENT_COMPANION_FACTION = 0x00023C01 AutoReadOnly
float Property CMD_JOIN_DIST = 1600.0 AutoReadOnly   ; set down this far out, with the front of our men
float Property CMD_FRONT = 1200.0 AutoReadOnly       ; idle farther than this from the target: he runs in
float Property CMD_HOME_UNSEEN = 4000.0 AutoReadOnly ; sent home once this far from the player
Actor CmdActor             ; who came (None: nobody)
ObjectReference CmdHome    ; where they stood before (a marker placed there)
int CmdBattle = 0          ; the battle they came to
bool CmdDown = false       ; went down in it (already counted as wounded)
Actor Property PCmdActor
    Actor Function Get()
        return CmdActor
    EndFunction
    Function Set(Actor v)
        CmdActor = v
    EndFunction
EndProperty
ObjectReference Property PCmdHome
    ObjectReference Function Get()
        return CmdHome
    EndFunction
    Function Set(ObjectReference v)
        CmdHome = v
    EndFunction
EndProperty
int Property PCmdBattle
    int Function Get()
        return CmdBattle
    EndFunction
    Function Set(int v)
        CmdBattle = v
    EndFunction
EndProperty
bool Property PCmdDown
    bool Function Get()
        return CmdDown
    EndFunction
    Function Set(bool v)
        CmdDown = v
    EndFunction
EndProperty
; The player inside the place of an assault (Inside3D, 2026-11-21).
int Property INSIDE_SQUAD_ALIAS = 23 AutoReadOnly  ; ref collection with a follow package (CK part S)
int Property POST_GUARDS_ALIAS = 24 AutoReadOnly  ; ref collection with a sandbox package: men at posts live there (CK part T)
int Property POST_WATCH_ALIAS = 25 AutoReadOnly  ; ref collection with a sit package: the man on watch (CK part U)
float Property WATCH_SHIFT_HOURS = 3.0 AutoReadOnly  ; game hours a man stands watch before another takes over
int Property WATCH_POST_FORM = 0x0005DD9B AutoReadOnly  ; NPCStandingInvGuardPost: an invisible place to stand watch
int Property BEDROLL_FORM = 0x000D75BC AutoReadOnly  ; NpcBedSleepingBagSleep01
float Property INSIDE_SQUAD_LEFT_BEHIND = 1500.0 AutoReadOnly  ; an idle man this far off steps up behind him
float Property INSIDE_SQUAD_RUN_FROM = 400.0 AutoReadOnly  ; an idle man this far from his goal runs to it
int InsideBattle = 0        ; the battle whose place he is in (0: none)
int InsideLastBattle = 0    ; the last one he was in (extras remembered for it)
int InsideExtrasLeft = 0    ; its extras alive when he came out (deleted then)
int InsideExtrasPending = 0 ; extras still to place (in the next room with theirs)
float InsideSweep = 0.0     ; share of the game's people found dead in each new room
Location InsideLoc
Faction InsideFaction
string InsideSide = ""
Cell[] InsideCells          ; rooms seen since he came in
Actor[] InsideTargets       ; the game's own of theirs, alive when seen
Actor[] InsideExtras
Actor[] InsideSquad
int Property PInsideBattle
    int Function Get()
        return InsideBattle
    EndFunction
    Function Set(int v)
        InsideBattle = v
    EndFunction
EndProperty
int Property PInsideLastBattle
    int Function Get()
        return InsideLastBattle
    EndFunction
    Function Set(int v)
        InsideLastBattle = v
    EndFunction
EndProperty
int Property PInsideExtrasLeft
    int Function Get()
        return InsideExtrasLeft
    EndFunction
    Function Set(int v)
        InsideExtrasLeft = v
    EndFunction
EndProperty
int Property PInsideExtrasPending
    int Function Get()
        return InsideExtrasPending
    EndFunction
    Function Set(int v)
        InsideExtrasPending = v
    EndFunction
EndProperty
float Property PInsideSweep
    float Function Get()
        return InsideSweep
    EndFunction
    Function Set(float v)
        InsideSweep = v
    EndFunction
EndProperty
Location Property PInsideLoc
    Location Function Get()
        return InsideLoc
    EndFunction
    Function Set(Location v)
        InsideLoc = v
    EndFunction
EndProperty
Faction Property PInsideFaction
    Faction Function Get()
        return InsideFaction
    EndFunction
    Function Set(Faction v)
        InsideFaction = v
    EndFunction
EndProperty
string Property PInsideSide
    string Function Get()
        return InsideSide
    EndFunction
    Function Set(string v)
        InsideSide = v
    EndFunction
EndProperty
Cell[] Property PInsideCells
    Cell[] Function Get()
        if !InsideCells
            InsideCells = new Cell[0]
        endif
        return InsideCells
    EndFunction
    Function Set(Cell[] v)
        InsideCells = v
    EndFunction
EndProperty
Actor[] Property PInsideTargets
    Actor[] Function Get()
        if !InsideTargets
            InsideTargets = new Actor[0]
        endif
        return InsideTargets
    EndFunction
    Function Set(Actor[] v)
        InsideTargets = v
    EndFunction
EndProperty
Actor[] Property PInsideExtras
    Actor[] Function Get()
        if !InsideExtras
            InsideExtras = new Actor[0]
        endif
        return InsideExtras
    EndFunction
    Function Set(Actor[] v)
        InsideExtras = v
    EndFunction
EndProperty
Actor[] Property PInsideSquad
    Actor[] Function Get()
        if !InsideSquad
            InsideSquad = new Actor[0]
        endif
        return InsideSquad
    EndFunction
    Function Set(Actor[] v)
        InsideSquad = v
    EndFunction
EndProperty
int PostsPick = 0      ; the Posts tab shows: 0 the site picked to build at, 1 our post picked
int HoloPageNow = -1   ; the holotape item that opened the window (message boxes if it fails)
int HoloItemNow = 0
int Property PReportKind
    int Function Get()
        return ReportKind
    EndFunction
    Function Set(int v)
        ReportKind = v
    EndFunction
EndProperty
int Property PReportPage
    int Function Get()
        return ReportPage
    EndFunction
    Function Set(int v)
        ReportPage = v
    EndFunction
EndProperty
int Property PPostsPick
    int Function Get()
        return PostsPick
    EndFunction
    Function Set(int v)
        PostsPick = v
    EndFunction
EndProperty
int Property PHoloPageNow
    int Function Get()
        return HoloPageNow
    EndFunction
    Function Set(int v)
        HoloPageNow = v
    EndFunction
EndProperty
int Property PHoloItemNow
    int Function Get()
        return HoloItemNow
    EndFunction
    Function Set(int v)
        HoloItemNow = v
    EndFunction
EndProperty
int WindowScreen = 0
bool WindowWanted = false
bool WindowReady = false
int WindowPolls = 0
string WindowNote = ""
int WindowKey = 0
int Property PAD_FIRST = 266 AutoReadOnly
int Property PAD_LAST = 281 AutoReadOnly
bool PadKeysOn = false
int MapSelLayer = -1
int MapSelIndex = -1
string MapActionKind = ""
string MapActionTarget = ""
string MapLoggedSource = ""
; switched in the command window and kept in the save (root1.SetOptions, list -4)
bool Property PWindowEasy = false Auto     ; easy reading on every page
bool Property PWindowKeyShut = false Auto  ; the War Map's key of factions shut to a tab

; ---------------------------------------------------------------- one-page orders (CK part J)
; One Order page
; and one Battle page where every button shows the whole page again, with back and
; forward on targets, plans and battles, the field commander on the page, troops by
; 5, and a garrison menu that sets any number. Page 5 = Order, page 6 = Battle,
; main menu item 6 = Garrisons.
int CommanderNow = 0  ; 0 none, 1 Preston Garvey, 2 Ronnie Shaw (DPLC:Plugin.SetFieldCommander)
Message Property DPLC_GarrisonMenu Auto
int GarrisonIndex = 0
int SpyMissionNow = 0
string[] SpyTargets
int SpyTargetIndex = 0
int SpyAgentRow = -1  ; the agent picked in the Agents list (Strike / Stay hidden)
int SpyAgentPick = 0  ; the named soldier to send as the agent (0: the best free one)
int SpyJobCount = 0   ; rows of agents out at the top of the Agents list (then the free ones)
int Property PSpyJobCount
    int Function Get()
        return SpyJobCount
    EndFunction
    Function Set(int v)
        SpyJobCount = v
    EndFunction
EndProperty
int ReliefOfficer = 0  ; the named soldier to lead relief (0: none)
string ReliefAdviceKey = ""  ; kind|target|source the men count was last set to the war's advice for
int SoldierIndex = 0  ; the Soldiers tab: soldier, post, record page
int DutyIndex = 0
int RecordSkip = 0
int Property SUPPLY_SCAN_MAX = 200 AutoReadOnly
int Property SUPPLY_KINDS_MAX = 40 AutoReadOnly

; ---------------------------------------------------------------- rear camps (3D)
; A big front has a real rear. Near a crossroads in a
; frontline sector we hold, a camp (tents, flag, sandbags, two Minutemen); near one
; in an organized enemy sector next to our ground (Gunners), their camp with guards
; (a target). Up to one camp at a time, near the player; deleted when he is far.
float Property CAMP_SHOW = 3500.0 AutoReadOnly
float Property CAMP_HIDE = 6000.0 AutoReadOnly
string CampNode = ""
ObjectReference CampAnchor
ObjectReference[] CampPieces
Actor[] CampMen
float CampX = 0.0
float CampY = 0.0
float Property PLACE_SHOW = 3500.0 AutoReadOnly
float Property PLACE_HIDE = 6000.0 AutoReadOnly
int Property PLACE_MEN_MAX = 8 AutoReadOnly
string PlaceShown = ""
int PlaceStageShown = 0
int PlaceOwnerShown = 0
ObjectReference PlaceAnchor
ObjectReference[] PlacePieces
Actor[] PlaceMen
int Property ROLE_TOWN = 1 AutoReadOnly
int Property ROLE_BASE = 2 AutoReadOnly
int Property ROLE_HOSPITAL = 3 AutoReadOnly
int Property ROLE_FACTORY = 4 AutoReadOnly
int Property ROLE_FOUNDRY = 5 AutoReadOnly
int Property ROLE_DEPOT = 6 AutoReadOnly
int Property ROLE_WATCH = 7 AutoReadOnly
; Our agent in their colours (2026-11-22): no sign he could be caught by; he is in their
; faction (they leave him be) and in PlayerAllyFaction and MinutemenFaction (we leave him
; be: the player's crosshair shows him friendly). Within AGENT_TALK he says where the
; leader is, once each time the player comes.
int Property PLAYER_ALLY_FACTION = 0x00106C30 AutoReadOnly  ; PlayerAllyFaction (Fallout4.esm)
float Property AGENT_TALK = 450.0 AutoReadOnly
float Property AGENT_OUT = 2500.0 AutoReadOnly  ; at least this far out from their place he waits
float Property AGENT_SHOW = 6000.0 AutoReadOnly  ; he comes when the player is this near their place
float Property AGENT_HIDE = 8000.0 AutoReadOnly  ; and goes when the player is this far from him
bool AgentTold = false
; In a fight (DPLC:Agents): our agent revealed and fighting for us, his name.
Actor AgentRevealed
string AgentRevealedName = ""
; Each agent's body, kept (disabled while the player is away) so the same person with the
; same face is there every time (seen 2026-11-22: a new face on every visit, sometimes a
; man for a woman's name). At most one per agent out; deleted when the agent is done.
Actor[] AgentBodies
string[] AgentBodyNames
float AgentSpawnAfter = 0.0  ; real time: no matching body found, try again then
float InsideCallAt = 0.0     ; real time: the next "they hold out inside: go in" reminder
; The barrage in 3D (2026-11-22): where the smoke round marked, when the shells land, how wide.
bool BarrageSet = false
float BarrageX = 0.0
float BarrageY = 0.0
float BarrageZ = 0.0
float BarrageLandAt = 0.0
float BarrageSpread = 1100.0
bool Property PBarrageSet
    bool Function Get()
        return BarrageSet
    EndFunction
    Function Set(bool v)
        BarrageSet = v
    EndFunction
EndProperty
float Property PBarrageX
    float Function Get()
        return BarrageX
    EndFunction
    Function Set(float v)
        BarrageX = v
    EndFunction
EndProperty
float Property PBarrageY
    float Function Get()
        return BarrageY
    EndFunction
    Function Set(float v)
        BarrageY = v
    EndFunction
EndProperty
float Property PBarrageZ
    float Function Get()
        return BarrageZ
    EndFunction
    Function Set(float v)
        BarrageZ = v
    EndFunction
EndProperty
float Property PBarrageLandAt
    float Function Get()
        return BarrageLandAt
    EndFunction
    Function Set(float v)
        BarrageLandAt = v
    EndFunction
EndProperty
float Property PBarrageSpread
    float Function Get()
        return BarrageSpread
    EndFunction
    Function Set(float v)
        BarrageSpread = v
    EndFunction
EndProperty
float Battle3DTheirBreak = 0.5  ; the share of each side down before it breaks in 3D (its defense plan)
float Battle3DOurBreak = 0.5
float Property PBattle3DTheirBreak
    float Function Get()
        return Battle3DTheirBreak
    EndFunction
    Function Set(float v)
        Battle3DTheirBreak = v
    EndFunction
EndProperty
float Property PBattle3DOurBreak
    float Function Get()
        return Battle3DOurBreak
    EndFunction
    Function Set(float v)
        Battle3DOurBreak = v
    EndFunction
EndProperty
Location ScanLocation        ; where the player was at the last background marker scan
float Property PInsideCallAt
    float Function Get()
        return InsideCallAt
    EndFunction
    Function Set(float v)
        InsideCallAt = v
    EndFunction
EndProperty
Actor[] Property PAgentBodies
    Actor[] Function Get()
        return AgentBodies
    EndFunction
    Function Set(Actor[] v)
        AgentBodies = v
    EndFunction
EndProperty
string[] Property PAgentBodyNames
    string[] Function Get()
        return AgentBodyNames
    EndFunction
    Function Set(string[] v)
        AgentBodyNames = v
    EndFunction
EndProperty
float Property PAgentSpawnAfter
    float Function Get()
        return AgentSpawnAfter
    EndFunction
    Function Set(float v)
        AgentSpawnAfter = v
    EndFunction
EndProperty
Actor Property PAgentRevealed
    Actor Function Get()
        return AgentRevealed
    EndFunction
    Function Set(Actor v)
        AgentRevealed = v
    EndFunction
EndProperty
string Property PAgentRevealedName
    string Function Get()
        return AgentRevealedName
    EndFunction
    Function Set(string v)
        AgentRevealedName = v
    EndFunction
EndProperty
bool Property PAgentTold
    bool Function Get()
        return AgentTold
    EndFunction
    Function Set(bool v)
        AgentTold = v
    EndFunction
EndProperty
string AgentZone = ""
Actor AgentActor

; ---------------------------------------------------------------- settlers' barricade (3D)
; In an uprising the settlers throw up a barricade
; facing the occupiers' side, stay behind it and fire from it, and charge out when
; they see we are winning (three quarters of the occupiers down). Pieces from the
; game (barricades, sandbags); deleted when the fight ends. With CK part M the
; settlers go into the Barricaders collection, whose package (also in combat) keeps
; them at BarricadeSpot; before it they are walked back to it.
int Property BARRICADE_SPOT_ALIAS = 20 AutoReadOnly  ; reference alias (CK part M)
int Property BARRICADERS_ALIAS = 21 AutoReadOnly  ; ref collection alias (CK part M)
ObjectReference BarricadeAnchor
ObjectReference[] BarricadePieces
bool SettlersCharged = false
int BarricadeHeldCount = -1  ; settlers given to the hold package (reset with the barricade)
; settlements pays from its workbench (components inside junk count) and a
; construction convoy carries the materials there as scrap; it can be ambushed. The
; size of the post (and its cost) follows the site's danger (balance.json tiers).
string[] SiteIds
int SiteIndex = 0

; Any size may be chosen (advice and a warning, no
; minimum). -1 = the size the danger advises. Checkpoints menu item 6 (CK part O).
int ChosenTier = -1
Message Property DPLC_CheckpointMenu Auto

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
int SetKilledByUs = 0      ; of an enemy post's soldiers, killed by the player, companions or our men
; Hands up, then kneeling bound (MoraleAndCrowd.HandsUp / RestrainLater, 2026-11-21).
float Property CAPTIVE_HANDS_UP = 6.0 AutoReadOnly  ; seconds with hands up before kneeling bound
Actor[] RestrainWho
float[] RestrainAt
Actor[] Sandboxed  ; in the PostGuards collection (MoraleAndCrowd.Sandbox)
Actor[] Property PSandboxed
    Actor[] Function Get()
        return Sandboxed
    EndFunction
    Function Set(Actor[] v)
        Sandboxed = v
    EndFunction
EndProperty
; The watch at posts and camps (DPLC:Watch, 2026-11-22): posts and who stands at each,
; the men of each place and the place (home) they live round.
ObjectReference[] WatchPosts
ObjectReference[] WatchHomes  ; parallel to WatchPosts
Actor[] WatchOn               ; parallel to WatchPosts (None: nobody yet)
Actor[] WatchMen
ObjectReference[] WatchMenHome  ; parallel to WatchMen
float WatchNext = 0.0  ; game time of the next change of the watch
ObjectReference[] Property PWatchPosts
    ObjectReference[] Function Get()
        return WatchPosts
    EndFunction
    Function Set(ObjectReference[] v)
        WatchPosts = v
    EndFunction
EndProperty
ObjectReference[] Property PWatchHomes
    ObjectReference[] Function Get()
        return WatchHomes
    EndFunction
    Function Set(ObjectReference[] v)
        WatchHomes = v
    EndFunction
EndProperty
Actor[] Property PWatchOn
    Actor[] Function Get()
        return WatchOn
    EndFunction
    Function Set(Actor[] v)
        WatchOn = v
    EndFunction
EndProperty
Actor[] Property PWatchMen
    Actor[] Function Get()
        return WatchMen
    EndFunction
    Function Set(Actor[] v)
        WatchMen = v
    EndFunction
EndProperty
ObjectReference[] Property PWatchMenHome
    ObjectReference[] Function Get()
        return WatchMenHome
    EndFunction
    Function Set(ObjectReference[] v)
        WatchMenHome = v
    EndFunction
EndProperty
float Property PWatchNext
    float Function Get()
        return WatchNext
    EndFunction
    Function Set(float v)
        WatchNext = v
    EndFunction
EndProperty
Actor[] Property PRestrainWho
    Actor[] Function Get()
        return RestrainWho
    EndFunction
    Function Set(Actor[] v)
        RestrainWho = v
    EndFunction
EndProperty
float[] Property PRestrainAt
    float[] Function Get()
        return RestrainAt
    EndFunction
    Function Set(float[] v)
        RestrainAt = v
    EndFunction
EndProperty
ObjectReference DebugPrefab  ; DPLC:Debug.Prefab's last one
ObjectReference Property PDebugPrefab
    ObjectReference Function Get()
        return DebugPrefab
    EndFunction
    Function Set(ObjectReference v)
        DebugPrefab = v
    EndFunction
EndProperty
ObjectReference[] DebugCamp  ; DPLC:Debug.Camp's pieces
ObjectReference[] Property PDebugCamp
    ObjectReference[] Function Get()
        if !DebugCamp
            DebugCamp = new ObjectReference[0]
        endif
        return DebugCamp
    EndFunction
    Function Set(ObjectReference[] v)
        DebugCamp = v
    EndFunction
EndProperty
float[] DebugCampAt  ; DPLC:Debug.Camp's sector and point [zone, x, y] while its clutter is taken away
float[] Property PDebugCampAt
    float[] Function Get()
        if !DebugCampAt
            DebugCampAt = new float[0]
        endif
        return DebugCampAt
    EndFunction
    Function Set(float[] v)
        DebugCampAt = v
    EndFunction
EndProperty
Actor[] DebugCampMen  ; DPLC:Debug.Camp's men
Actor[] Property PDebugCampMen
    Actor[] Function Get()
        if !DebugCampMen
            DebugCampMen = new Actor[0]
        endif
        return DebugCampMen
    EndFunction
    Function Set(Actor[] v)
        DebugCampMen = v
    EndFunction
EndProperty
float Property POST_GROUND = 1200.0 AutoReadOnly  ; a post's ground: others hostile in it are found dead as it comes up
int Property PSetKilledByUs
    int Function Get()
        return SetKilledByUs
    EndFunction
    Function Set(int v)
        SetKilledByUs = v
    EndFunction
EndProperty
ObjectReference SetAnchor  ; two persistent markers, placed once and moved
ObjectReference SetCursor
float TickX = 0.0
float TickY = 0.0
float MapX = 0.0  ; where the player is on the Commonwealth map (inside: the place he is in)
float MapY = 0.0
float TickZ = 0.0
bool TickOutdoors = false
int TickLocSeq = 0
int ScanLocSeq = -1
int ZoneSweepTicks = 0
bool ArtillerySeeded = false
Actor[] YardVanilla  ; vanilla enemies already standing in the yard during a 3D battle (never deleted)
Actor ThePlayer  ; Me(), asked once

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
int Property DISTANT_MIN = 2500 AutoReadOnly  ; closer than this the player is at the battle
int Property DISTANT_MAX = 60000 AutoReadOnly
float Property DISTANT_SHOW = 3500.0 AutoReadOnly  ; effects at most this far from the player, toward the battle
int DistantLoggedAt = 0             ; distance (/1000) of the battle last logged
float Property VERTIBIRD_CLEAR = 4000.0 AutoReadOnly  ; a vertibird never comes closer than this
int Property SMOKE_TICKS = 36 AutoReadOnly  ; a smoke column stays about 3 minutes (5 s ticks)
ObjectReference DistantCursor
ObjectReference DistantSmoke
int DistantSmokeTicks = 0
ObjectReference DistantPlume      ; a long plume farther off (2026-11-11)
int DistantPlumeTicks = 0
ObjectReference DistantVertibird
int DistantVertibirdTicks = 0
float DistantVertibirdStartX = 0.0
float DistantVertibirdStartY = 0.0
bool VertibirdStuck = false        ; a static that would not move: no more passes
int DistantQuietTicks = 0
float Property DISTANT_SMOKE_MAX = 11000.0 AutoReadOnly  ; farther, the ground there is not loaded
float Property DISTANT_GUNFIRE_MAX = 14000.0 AutoReadOnly
float Property GUNFIRE_EARSHOT = 4500.0 AutoReadOnly  ; shots farther than this are not heard
int Property GROUND_SPOTS = 3 AutoReadOnly
float[] GroundX
float[] GroundY
float[] GroundZ
int GroundCount = 0
float GroundForX = 0.0
float GroundForY = 0.0
int Property GUNFIRE_TIMER = 2 AutoReadOnly
int GunfireLeft = 0
bool GunfireGunners = false
ObjectReference GunfireSpot

; Blowing up our own posts: pick one (nearest first, the
; marker follows), then blow it up. During a raid the defenders fall back in order.
string[] OwnPostIds
int OwnPostIndex = 0
int Property PLAN_BARRAGE = 7 AutoReadOnly
float Property LOW_CHANCE = 0.25 AutoReadOnly
bool MarkerPending = false
bool PendingDailyReport = false
string[] PendingBoxes
int[] PendingZoneAttacks
float[] PendingZoneChances
float[] PendingZoneHours
string[] PendingSettleAttacks
float[] PendingSettleChances
float[] PendingSettleHours
ObjectReference OrderMarker
ObjectReference[] ArmyMarkers
float[] ArmyMarkerX
float[] ArmyMarkerY
bool[] ArmySlotOn
int ArmyShownLast = 0
Location ShownTargetLocation  ; the place the objective's text names now
; The one occupied settlement the Liberate objective points at: the last one picked as a
; Liberate target in the command window ("" none; SettlementWar.RefreshOccupied).
string LiberateNode = ""
string Property PLiberateNode
    string Function Get()
        return LiberateNode
    EndFunction
    Function Set(string v)
        LiberateNode = v
    EndFunction
EndProperty

; Recruits per day follow the settlements the player owns and Minutemen progress.
int Property STANDING_ABSENT = 0 AutoReadOnly
int Property STANDING_FRIENDLY = 1 AutoReadOnly
int Property STANDING_NEUTRAL = 2 AutoReadOnly
int Property STANDING_HOSTILE = 3 AutoReadOnly
int Property STANDING_DESTROYED = 4 AutoReadOnly
int Property BOS_FACTION = 0x0005DE41 AutoReadOnly
int Property RAILROAD_FACTION = 0x000994F6 AutoReadOnly
int Property INSTITUTE_FACTION = 0x0005E558 AutoReadOnly
int Property BOS201_SHADOW_OF_STEEL = 0x0002BF21 AutoReadOnly  ; the Prydwen arrives
int Property RR101_ROAD_TO_FREEDOM = 0x000459D2 AutoReadOnly  ; the player finds the Railroad
int Property INST306_END_OF_THE_LINE = 0x000AC7B3 AutoReadOnly  ; Institute destroys the Railroad
int Property BOS302B_TACTICAL_THINKING = 0x00107A1C AutoReadOnly  ; Brotherhood destroys the Railroad (BoS302B)
int Property INST307_AIRSHIP_DOWN = 0x000BACFF AutoReadOnly  ; Prydwen destroyed (Institute)
int Property RR303_ROCKETS_RED_GLARE = 0x00043275 AutoReadOnly  ; Prydwen destroyed (Railroad)
int Property MINDESTBOS_WITH_OUR_POWERS_COMBINED = 0x000DFB3C AutoReadOnly  ; Prydwen destroyed (Minutemen)
int Property MQ207_INSTITUTIONALIZED = 0x000229EC AutoReadOnly  ; the player reaches the Institute
int Property MQ302BOS_NUCLEAR_OPTION = 0x0010C64B AutoReadOnly  ; Institute destroyed
int Property MQ302MIN_NUCLEAR_OPTION = 0x0010C64A AutoReadOnly
int Property MQ302RR_NUCLEAR_OPTION = 0x0010C64C AutoReadOnly

; ---------------------------------------------------------------- cargo on the road
; Creatures carry nothing off: what a convoy beaten by ghouls, mirelurks or a
; deathclaw carried waits where it fell. When the player comes near, it is put in a
; bag on the ground there (the bag goes when the cell unloads).
float Property RoadLootRadius = 2500.0 AutoReadOnly
ObjectReference RoadLootCursor

; ---------------------------------------------------------------- raided gear

; When the player approaches a lair holding stolen cargo, its residents pick up
; the actual weapons and armor. The rest goes into the lair's boss container.

; ---------------------------------------------------------------- New bare save-state fields (phase 2)
ObjectReference[] TransitLockers
int[] TransitConvoyIds
bool DefendCastleDone = false

; ---------------------------------------------------------------- AE 1.11.240 3D / tactical / environment fields (pure script vars, zero VMAD change)
int GunfireFactionCode = 0
float GunfireBattleX = 0.0
float GunfireBattleY = 0.0
float GunfireBattleZ = 0.0
ObjectReference DistantShooter
ObjectReference ArtillerySkyMarker
ObjectReference FlareMarker
float LastPostFlareTime = -100.0
int EnvWeather = 0
bool RadioFreedomOn = false
bool CampLightsOn = true
float LastRadioCueTime = -100.0
int[] FlagSwapKeys
ObjectReference[] FlagSwapOrig
ObjectReference[] FlagSwapClean
bool[] FlagSwapIsSwap
bool[] FlagSwapDressed  ; per placed flag: false = still waits for its clean material (3D not loaded)
bool FlagSwapInterior = false
Cell FlagSwapCell
float[] MarchWaypoints
int MarchWaypointIndex = 0
float MarchLastX = 0.0
float MarchLastY = 0.0
int MarchStalls = 0
bool MarchCrowded = false
RefCollectionAlias MarchCrowdCache = None
Actor[] CrewMen
ObjectReference[] CrewProps
ObjectReference[] CrewSpots  ; the work furniture of each of PCrewMen, by index
int CrewUnsnapped = 0       ; crew men not yet in their furniture (no 3D yet)
string CrewSite = ""
string CrewKey = ""
string[] PlaceIds
int PlaceIndex = 0
int PlaceItem = -1
bool PlaceInside = false  ; the Places page has a room open in 3D (a door was clicked)
string StatusPath = ""  ; where DPLCStatus.swf ended up in the HUD ("" not loaded)
string StatusText = ""  ; what it shows now
bool StatusLoading = false
Cell IntPostCell
ObjectReference[] IntPostPieces
Actor[] IntPostMen
Actor[] DefendAllies
ObjectReference AgentMoveGoal
float AgentNextMoveAt = 0.0
int AgentMoveAngle = 0
int[] FleeTicks

; ---------------------------------------------------------------- Full Property wrappers for bare save-state fields (zero VMAD change)
int Property PTicksToRecruit
    int Function Get()
        return TicksToRecruit
    EndFunction
    Function Set(int v)
        TicksToRecruit = v
    EndFunction
EndProperty
ObjectReference Property PSOSMarker
    ObjectReference Function Get()
        return SOSMarker
    EndFunction
    Function Set(ObjectReference v)
        SOSMarker = v
    EndFunction
EndProperty
int Property PActiveSOS
    int Function Get()
        return ActiveSOS
    EndFunction
    Function Set(int v)
        ActiveSOS = v
    EndFunction
EndProperty
string Property PActiveSOSFaction
    string Function Get()
        return ActiveSOSFaction
    EndFunction
    Function Set(string v)
        ActiveSOSFaction = v
    EndFunction
EndProperty
bool Property PActiveSOSGlowing
    bool Function Get()
        return ActiveSOSGlowing
    EndFunction
    Function Set(bool v)
        ActiveSOSGlowing = v
    EndFunction
EndProperty
bool Property PActiveSOSMarch
    bool Function Get()
        return ActiveSOSMarch
    EndFunction
    Function Set(bool v)
        ActiveSOSMarch = v
    EndFunction
EndProperty
bool Property PActiveSOSEngaged
    bool Function Get()
        return ActiveSOSEngaged
    EndFunction
    Function Set(bool v)
        ActiveSOSEngaged = v
    EndFunction
EndProperty
Actor[] Property PSpawnedAttackers
    Actor[] Function Get()
        return SpawnedAttackers
    EndFunction
    Function Set(Actor[] v)
        SpawnedAttackers = v
    EndFunction
EndProperty
Actor[] Property PSpawnedConvoy
    Actor[] Function Get()
        return SpawnedConvoy
    EndFunction
    Function Set(Actor[] v)
        SpawnedConvoy = v
    EndFunction
EndProperty
bool Property PScanningMarkers
    bool Function Get()
        return ScanningMarkers
    EndFunction
    Function Set(bool v)
        ScanningMarkers = v
    EndFunction
EndProperty
int Property PPlaceMentionNext Auto Hidden
string Property POverrunId Auto Hidden
Actor[] Property PCampGuards Auto Hidden
ObjectReference Property PCampMarker Auto Hidden
int Property PSS2Ticks Auto Hidden  ; DPLC:SS2Link: ticks to the next look
int Property PSS2Look Auto Hidden
string Property PModsTold Auto Hidden  ; "|Sim Settlements 2|": patches the player was told of
ObjectReference[] Property PPlaceReadables Auto Hidden
float Property PLastMarkerScan
    float Function Get()
        return LastMarkerScan
    EndFunction
    Function Set(float v)
        LastMarkerScan = v
    EndFunction
EndProperty
int Property PSiteNotes
    int Function Get()
        return SiteNotes
    EndFunction
    Function Set(int v)
        SiteNotes = v
    EndFunction
EndProperty
int Property PVisibleMarch
    int Function Get()
        return VisibleMarch
    EndFunction
    Function Set(int v)
        VisibleMarch = v
    EndFunction
EndProperty
Actor[] Property PMarchers
    Actor[] Function Get()
        return Marchers
    EndFunction
    Function Set(Actor[] v)
        Marchers = v
    EndFunction
EndProperty
Actor[] Property PHandOver
    Actor[] Function Get()
        return HandOver
    EndFunction
    Function Set(Actor[] v)
        HandOver = v
    EndFunction
EndProperty
ObjectReference Property PMarchGoal
    ObjectReference Function Get()
        return MarchGoal
    EndFunction
    Function Set(ObjectReference v)
        MarchGoal = v
    EndFunction
EndProperty
float Property PMarchGoalX
    float Function Get()
        return MarchGoalX
    EndFunction
    Function Set(float v)
        MarchGoalX = v
    EndFunction
EndProperty
float Property PMarchGoalY
    float Function Get()
        return MarchGoalY
    EndFunction
    Function Set(float v)
        MarchGoalY = v
    EndFunction
EndProperty
int Property PHeldShown
    int Function Get()
        return HeldShown
    EndFunction
    Function Set(int v)
        HeldShown = v
    EndFunction
EndProperty
Actor[] Property PHeldMen
    Actor[] Function Get()
        return HeldMen
    EndFunction
    Function Set(Actor[] v)
        HeldMen = v
    EndFunction
EndProperty
ObjectReference[] Property PHeldCamp
    ObjectReference[] Function Get()
        return HeldCamp
    EndFunction
    Function Set(ObjectReference[] v)
        HeldCamp = v
    EndFunction
EndProperty
ObjectReference Property PHeldAnchor
    ObjectReference Function Get()
        return HeldAnchor
    EndFunction
    Function Set(ObjectReference v)
        HeldAnchor = v
    EndFunction
EndProperty
float Property PHeldX
    float Function Get()
        return HeldX
    EndFunction
    Function Set(float v)
        HeldX = v
    EndFunction
EndProperty
float Property PHeldY
    float Function Get()
        return HeldY
    EndFunction
    Function Set(float v)
        HeldY = v
    EndFunction
EndProperty
int Property PBattle3DId
    int Function Get()
        return Battle3DId
    EndFunction
    Function Set(int v)
        Battle3DId = v
    EndFunction
EndProperty
string Property PBattle3DFaction
    string Function Get()
        return Battle3DFaction
    EndFunction
    Function Set(string v)
        Battle3DFaction = v
    EndFunction
EndProperty
float Property PBattle3DOurs
    float Function Get()
        return Battle3DOurs
    EndFunction
    Function Set(float v)
        Battle3DOurs = v
    EndFunction
EndProperty
float Property PBattle3DEnemy
    float Function Get()
        return Battle3DEnemy
    EndFunction
    Function Set(float v)
        Battle3DEnemy = v
    EndFunction
EndProperty
Actor[] Property POur3D
    Actor[] Function Get()
        return Our3D
    EndFunction
    Function Set(Actor[] v)
        Our3D = v
    EndFunction
EndProperty
Actor[] Property PEnemy3D
    Actor[] Function Get()
        return Enemy3D
    EndFunction
    Function Set(Actor[] v)
        Enemy3D = v
    EndFunction
EndProperty
Actor[] Property PDead3D
    Actor[] Function Get()
        return Dead3D
    EndFunction
    Function Set(Actor[] v)
        Dead3D = v
    EndFunction
EndProperty
bool Property POur3DBroken
    bool Function Get()
        return Our3DBroken
    EndFunction
    Function Set(bool v)
        Our3DBroken = v
    EndFunction
EndProperty
bool Property PEnemy3DBroken
    bool Function Get()
        return Enemy3DBroken
    EndFunction
    Function Set(bool v)
        Enemy3DBroken = v
    EndFunction
EndProperty
float Property PBattle3DOurSide
    float Function Get()
        return Battle3DOurSide
    EndFunction
    Function Set(float v)
        Battle3DOurSide = v
    EndFunction
EndProperty
ObjectReference Property PBattle3DMarker
    ObjectReference Function Get()
        return Battle3DMarker
    EndFunction
    Function Set(ObjectReference v)
        Battle3DMarker = v
    EndFunction
EndProperty
int Property PBattle3DPlan
    int Function Get()
        return Battle3DPlan
    EndFunction
    Function Set(int v)
        Battle3DPlan = v
    EndFunction
EndProperty
int Property PBattle3DShells
    int Function Get()
        return Battle3DShells
    EndFunction
    Function Set(int v)
        Battle3DShells = v
    EndFunction
EndProperty
bool Property PBattle3DReady
    bool Function Get()
        return Battle3DReady
    EndFunction
    Function Set(bool v)
        Battle3DReady = v
    EndFunction
EndProperty
int Property PBattle3DPhase
    int Function Get()
        return Battle3DPhase
    EndFunction
    Function Set(int v)
        Battle3DPhase = v
    EndFunction
EndProperty
float Property PBattle3DStartTime
    float Function Get()
        return Battle3DStartTime
    EndFunction
    Function Set(float v)
        Battle3DStartTime = v
    EndFunction
EndProperty
float Property PBattle3DLastSally
    float Function Get()
        return Battle3DLastSally
    EndFunction
    Function Set(float v)
        Battle3DLastSally = v
    EndFunction
EndProperty
Actor[] Property PReserve3D
    Actor[] Function Get()
        return Reserve3D
    EndFunction
    Function Set(Actor[] v)
        Reserve3D = v
    EndFunction
EndProperty
int Property PLyingLowBattle
    int Function Get()
        return LyingLowBattle
    EndFunction
    Function Set(int v)
        LyingLowBattle = v
    EndFunction
EndProperty
float Property PLyingLowX
    float Function Get()
        return LyingLowX
    EndFunction
    Function Set(float v)
        LyingLowX = v
    EndFunction
EndProperty
float Property PLyingLowY
    float Function Get()
        return LyingLowY
    EndFunction
    Function Set(float v)
        LyingLowY = v
    EndFunction
EndProperty
Actor[] Property PLyingLowMen
    Actor[] Function Get()
        return LyingLowMen
    EndFunction
    Function Set(Actor[] v)
        LyingLowMen = v
    EndFunction
EndProperty
ObjectReference Property PLyingLowAnchor
    ObjectReference Function Get()
        return LyingLowAnchor
    EndFunction
    Function Set(ObjectReference v)
        LyingLowAnchor = v
    EndFunction
EndProperty
float Property PBattle3DOursShown
    float Function Get()
        return Battle3DOursShown
    EndFunction
    Function Set(float v)
        Battle3DOursShown = v
    EndFunction
EndProperty
float Property PBattle3DEnemyShown
    float Function Get()
        return Battle3DEnemyShown
    EndFunction
    Function Set(float v)
        Battle3DEnemyShown = v
    EndFunction
EndProperty
int Property PBattle3DLeft
    int Function Get()
        return Battle3DLeft
    EndFunction
    Function Set(int v)
        Battle3DLeft = v
    EndFunction
EndProperty
int Property PCloseInTicks
    int Function Get()
        return CloseInTicks
    EndFunction
    Function Set(int v)
        CloseInTicks = v
    EndFunction
EndProperty
RefCollectionAlias Property PCrowdCache
    RefCollectionAlias Function Get()
        return CrowdCache
    EndFunction
    Function Set(RefCollectionAlias v)
        CrowdCache = v
    EndFunction
EndProperty
Actor[] Property PRunners
    Actor[] Function Get()
        return Runners
    EndFunction
    Function Set(Actor[] v)
        Runners = v
    EndFunction
EndProperty
ObjectReference[] Property PRunnerGoals
    ObjectReference[] Function Get()
        return RunnerGoals
    EndFunction
    Function Set(ObjectReference[] v)
        RunnerGoals = v
    EndFunction
EndProperty
int Property PTidyTicks
    int Function Get()
        return TidyTicks
    EndFunction
    Function Set(int v)
        TidyTicks = v
    EndFunction
EndProperty
ActorValue Property PSpeedMultCache
    ActorValue Function Get()
        return SpeedMultCache
    EndFunction
    Function Set(ActorValue v)
        SpeedMultCache = v
    EndFunction
EndProperty
ObjectReference Property PFallBackGoal
    ObjectReference Function Get()
        return FallBackGoal
    EndFunction
    Function Set(ObjectReference v)
        FallBackGoal = v
    EndFunction
EndProperty
Actor[] Property PWithdrawing
    Actor[] Function Get()
        return Withdrawing
    EndFunction
    Function Set(Actor[] v)
        Withdrawing = v
    EndFunction
EndProperty
Actor[] Property PWithdrawDone
    Actor[] Function Get()
        return WithdrawDone
    EndFunction
    Function Set(Actor[] v)
        WithdrawDone = v
    EndFunction
EndProperty
ObjectReference Property PWithdrawGoal
    ObjectReference Function Get()
        return WithdrawGoal
    EndFunction
    Function Set(ObjectReference v)
        WithdrawGoal = v
    EndFunction
EndProperty
float Property PWithdrawSince
    float Function Get()
        return WithdrawSince
    EndFunction
    Function Set(float v)
        WithdrawSince = v
    EndFunction
EndProperty
int Property PWithdrawTicks
    int Function Get()
        return WithdrawTicks
    EndFunction
    Function Set(int v)
        WithdrawTicks = v
    EndFunction
EndProperty
ObjectReference[] Property PFallBackGoals
    ObjectReference[] Function Get()
        return FallBackGoals
    EndFunction
    Function Set(ObjectReference[] v)
        FallBackGoals = v
    EndFunction
EndProperty
Actor[] Property PLingering
    Actor[] Function Get()
        return Lingering
    EndFunction
    Function Set(Actor[] v)
        Lingering = v
    EndFunction
EndProperty
float[] Property PLingerSince
    float[] Function Get()
        return LingerSince
    EndFunction
    Function Set(float[] v)
        LingerSince = v
    EndFunction
EndProperty
int Property PLingerCursor
    int Function Get()
        return LingerCursor
    EndFunction
    Function Set(int v)
        LingerCursor = v
    EndFunction
EndProperty
Actor[] Property PCaptivesOurs
    Actor[] Function Get()
        return CaptivesOurs
    EndFunction
    Function Set(Actor[] v)
        CaptivesOurs = v
    EndFunction
EndProperty
Actor[] Property PCaptivesVanilla
    Actor[] Function Get()
        return CaptivesVanilla
    EndFunction
    Function Set(Actor[] v)
        CaptivesVanilla = v
    EndFunction
EndProperty
bool Property PCaptivesReady
    bool Function Get()
        return CaptivesReady
    EndFunction
    Function Set(bool v)
        CaptivesReady = v
    EndFunction
EndProperty
Faction Property PCaptivesFaction
    Faction Function Get()
        return CaptivesFaction
    EndFunction
    Function Set(Faction v)
        CaptivesFaction = v
    EndFunction
EndProperty
ObjectReference Property PCaptivesAt
    ObjectReference Function Get()
        return CaptivesAt
    EndFunction
    Function Set(ObjectReference v)
        CaptivesAt = v
    EndFunction
EndProperty
ObjectReference[] Property PFleeGoals
    ObjectReference[] Function Get()
        return FleeGoals
    EndFunction
    Function Set(ObjectReference[] v)
        FleeGoals = v
    EndFunction
EndProperty
float[] Property PFleeSince
    float[] Function Get()
        return FleeSince
    EndFunction
    Function Set(float[] v)
        FleeSince = v
    EndFunction
EndProperty
bool[] Property PFleeOrderly
    bool[] Function Get()
        return FleeOrderly
    EndFunction
    Function Set(bool[] v)
        FleeOrderly = v
    EndFunction
EndProperty
bool Property PSOSBroken
    bool Function Get()
        return SOSBroken
    EndFunction
    Function Set(bool v)
        SOSBroken = v
    EndFunction
EndProperty
bool Property PSOSEscortBroken
    bool Function Get()
        return SOSEscortBroken
    EndFunction
    Function Set(bool v)
        SOSEscortBroken = v
    EndFunction
EndProperty
bool Property PSOSWaveCalled
    bool Function Get()
        return SOSWaveCalled
    EndFunction
    Function Set(bool v)
        SOSWaveCalled = v
    EndFunction
EndProperty
int Property PSOSWave2
    int Function Get()
        return SOSWave2
    EndFunction
    Function Set(int v)
        SOSWave2 = v
    EndFunction
EndProperty
Actor[] Property PEscortActors
    Actor[] Function Get()
        return EscortActors
    EndFunction
    Function Set(Actor[] v)
        EscortActors = v
    EndFunction
EndProperty
int[] Property PEscortConvoys
    int[] Function Get()
        return EscortConvoys
    EndFunction
    Function Set(int[] v)
        EscortConvoys = v
    EndFunction
EndProperty
string[] Property PEscortHomes
    string[] Function Get()
        return EscortHomes
    EndFunction
    Function Set(string[] v)
        EscortHomes = v
    EndFunction
EndProperty
int Property PClearedScanAt
    int Function Get()
        return ClearedScanAt
    EndFunction
    Function Set(int v)
        ClearedScanAt = v
    EndFunction
EndProperty
int Property PAreaZone
    int Function Get()
        return AreaZone
    EndFunction
    Function Set(int v)
        AreaZone = v
    EndFunction
EndProperty
bool Property PAreaSeen
    bool Function Get()
        return AreaSeen
    EndFunction
    Function Set(bool v)
        AreaSeen = v
    EndFunction
EndProperty
bool[] Property PVacantAway
    bool[] Function Get()
        return VacantAway
    EndFunction
    Function Set(bool[] v)
        VacantAway = v
    EndFunction
EndProperty
int Property PReportEveryRounds
    int Function Get()
        return ReportEveryRounds
    EndFunction
    Function Set(int v)
        ReportEveryRounds = v
    EndFunction
EndProperty
int Property PLastRaidZone
    int Function Get()
        return LastRaidZone
    EndFunction
    Function Set(int v)
        LastRaidZone = v
    EndFunction
EndProperty
float Property PLastRaidDay
    float Function Get()
        return LastRaidDay
    EndFunction
    Function Set(float v)
        LastRaidDay = v
    EndFunction
EndProperty
float Property PLastRaidMen
    float Function Get()
        return LastRaidMen
    EndFunction
    Function Set(float v)
        LastRaidMen = v
    EndFunction
EndProperty
string Property PDefendNode
    string Function Get()
        return DefendNode
    EndFunction
    Function Set(string v)
        DefendNode = v
    EndFunction
EndProperty
Actor[] Property PDefendAttackers
    Actor[] Function Get()
        return DefendAttackers
    EndFunction
    Function Set(Actor[] v)
        DefendAttackers = v
    EndFunction
EndProperty
bool Property PDefendEngaged
    bool Function Get()
        return DefendEngaged
    EndFunction
    Function Set(bool v)
        DefendEngaged = v
    EndFunction
EndProperty
Location Property PDefendScanAt
    Location Function Get()
        return DefendScanAt
    EndFunction
    Function Set(Location v)
        DefendScanAt = v
    EndFunction
EndProperty
bool Property PDefendRescan
    bool Function Get()
        return DefendRescan
    EndFunction
    Function Set(bool v)
        DefendRescan = v
    EndFunction
EndProperty
bool Property PDefendDiagDone
    bool Function Get()
        return DefendDiagDone
    EndFunction
    Function Set(bool v)
        DefendDiagDone = v
    EndFunction
EndProperty
int Property PDefendBattle
    int Function Get()
        return DefendBattle
    EndFunction
    Function Set(int v)
        DefendBattle = v
    EndFunction
EndProperty
float Property PDefendBattleEnemy
    float Function Get()
        return DefendBattleEnemy
    EndFunction
    Function Set(float v)
        DefendBattleEnemy = v
    EndFunction
EndProperty
bool Property PDefendBroken
    bool Function Get()
        return DefendBroken
    EndFunction
    Function Set(bool v)
        DefendBroken = v
    EndFunction
EndProperty
bool Property PZoneDefendOn
    bool Function Get()
        return ZoneDefendOn
    EndFunction
    Function Set(bool v)
        ZoneDefendOn = v
    EndFunction
EndProperty
int Property PZoneDefendZone
    int Function Get()
        return ZoneDefendZone
    EndFunction
    Function Set(int v)
        ZoneDefendZone = v
    EndFunction
EndProperty
Actor[] Property PZoneDefendAttackers
    Actor[] Function Get()
        return ZoneDefendAttackers
    EndFunction
    Function Set(Actor[] v)
        ZoneDefendAttackers = v
    EndFunction
EndProperty
bool Property PZoneDefendBroken
    bool Function Get()
        return ZoneDefendBroken
    EndFunction
    Function Set(bool v)
        ZoneDefendBroken = v
    EndFunction
EndProperty
int Property PZoneDefendCalled
    int Function Get()
        return ZoneDefendCalled
    EndFunction
    Function Set(int v)
        ZoneDefendCalled = v
    EndFunction
EndProperty
bool Property PDefendWaveCalled
    bool Function Get()
        return DefendWaveCalled
    EndFunction
    Function Set(bool v)
        DefendWaveCalled = v
    EndFunction
EndProperty
int Property PDefendWave2
    int Function Get()
        return DefendWave2
    EndFunction
    Function Set(int v)
        DefendWave2 = v
    EndFunction
EndProperty
string Property POccupiedNode
    string Function Get()
        return OccupiedNode
    EndFunction
    Function Set(string v)
        OccupiedNode = v
    EndFunction
EndProperty
Actor[] Property POccupierActors
    Actor[] Function Get()
        return OccupierActors
    EndFunction
    Function Set(Actor[] v)
        OccupierActors = v
    EndFunction
EndProperty
bool Property POccupyBroken
    bool Function Get()
        return OccupyBroken
    EndFunction
    Function Set(bool v)
        OccupyBroken = v
    EndFunction
EndProperty
Actor[] Property PCaptiveSettlers
    Actor[] Function Get()
        return CaptiveSettlers
    EndFunction
    Function Set(Actor[] v)
        CaptiveSettlers = v
    EndFunction
EndProperty
Actor[] Property PTurretsOff
    Actor[] Function Get()
        return TurretsOff
    EndFunction
    Function Set(Actor[] v)
        TurretsOff = v
    EndFunction
EndProperty
Actor[] Property PTurretsHidden
    Actor[] Function Get()
        return TurretsHidden
    EndFunction
    Function Set(Actor[] v)
        TurretsHidden = v
    EndFunction
EndProperty
bool Property PBreakoutRolled
    bool Function Get()
        return BreakoutRolled
    EndFunction
    Function Set(bool v)
        BreakoutRolled = v
    EndFunction
EndProperty
bool Property PBarricadeTried
    bool Function Get()
        return BarricadeTried
    EndFunction
    Function Set(bool v)
        BarricadeTried = v
    EndFunction
EndProperty
Actor[] Property POccupyAllies
    Actor[] Function Get()
        return OccupyAllies
    EndFunction
    Function Set(Actor[] v)
        OccupyAllies = v
    EndFunction
EndProperty
ObjectReference Property POccupyBench
    ObjectReference Function Get()
        return OccupyBench
    EndFunction
    Function Set(ObjectReference v)
        OccupyBench = v
    EndFunction
EndProperty
Location Property POccupyLoc
    Location Function Get()
        return OccupyLoc
    EndFunction
    Function Set(Location v)
        OccupyLoc = v
    EndFunction
EndProperty
string Property POccupyEnemy
    string Function Get()
        return OccupyEnemy
    EndFunction
    Function Set(string v)
        OccupyEnemy = v
    EndFunction
EndProperty
int Property POccupyTicks
    int Function Get()
        return OccupyTicks
    EndFunction
    Function Set(int v)
        OccupyTicks = v
    EndFunction
EndProperty
float Property POccupyX
    float Function Get()
        return OccupyX
    EndFunction
    Function Set(float v)
        OccupyX = v
    EndFunction
EndProperty
float Property POccupyY
    float Function Get()
        return OccupyY
    EndFunction
    Function Set(float v)
        OccupyY = v
    EndFunction
EndProperty
string Property POccupyWaitLogged
    string Function Get()
        return OccupyWaitLogged
    EndFunction
    Function Set(string v)
        OccupyWaitLogged = v
    EndFunction
EndProperty
Actor[] Property PBarricaders
    Actor[] Function Get()
        return Barricaders
    EndFunction
    Function Set(Actor[] v)
        Barricaders = v
    EndFunction
EndProperty
string Property PSweepActive
    string Function Get()
        return SweepActive
    EndFunction
    Function Set(string v)
        SweepActive = v
    EndFunction
EndProperty
float Property PSweepLastKillDay
    float Function Get()
        return SweepLastKillDay
    EndFunction
    Function Set(float v)
        SweepLastKillDay = v
    EndFunction
EndProperty
bool Property PSweepDiagDone
    bool Function Get()
        return SweepDiagDone
    EndFunction
    Function Set(bool v)
        SweepDiagDone = v
    EndFunction
EndProperty
int Property PSweepTicks
    int Function Get()
        return SweepTicks
    EndFunction
    Function Set(int v)
        SweepTicks = v
    EndFunction
EndProperty
float[] Property PZoneSweepLastKill
    float[] Function Get()
        return ZoneSweepLastKill
    EndFunction
    Function Set(float[] v)
        ZoneSweepLastKill = v
    EndFunction
EndProperty
int Property POrderKind
    int Function Get()
        return OrderKind
    EndFunction
    Function Set(int v)
        OrderKind = v
    EndFunction
EndProperty
string[] Property POrderTargetIds
    string[] Function Get()
        return OrderTargetIds
    EndFunction
    Function Set(string[] v)
        OrderTargetIds = v
    EndFunction
EndProperty
int Property POrderIndex
    int Function Get()
        return OrderIndex
    EndFunction
    Function Set(int v)
        OrderIndex = v
    EndFunction
EndProperty
int Property POrderPlan
    int Function Get()
        return OrderPlan
    EndFunction
    Function Set(int v)
        OrderPlan = v
    EndFunction
EndProperty
int Property POrderTroops
    int Function Get()
        return OrderTroops
    EndFunction
    Function Set(int v)
        OrderTroops = v
    EndFunction
EndProperty
int Property POrderBattleIndex
    int Function Get()
        return OrderBattleIndex
    EndFunction
    Function Set(int v)
        OrderBattleIndex = v
    EndFunction
EndProperty
int Property POrderBattlePlan
    int Function Get()
        return OrderBattlePlan
    EndFunction
    Function Set(int v)
        OrderBattlePlan = v
    EndFunction
EndProperty
bool Property PHolotapeGiven
    bool Function Get()
        return HolotapeGiven
    EndFunction
    Function Set(bool v)
        HolotapeGiven = v
    EndFunction
EndProperty
int Property PWindowScreen
    int Function Get()
        return WindowScreen
    EndFunction
    Function Set(int v)
        WindowScreen = v
    EndFunction
EndProperty
bool Property PWindowWanted
    bool Function Get()
        return WindowWanted
    EndFunction
    Function Set(bool v)
        WindowWanted = v
    EndFunction
EndProperty
bool Property PWindowReady
    bool Function Get()
        return WindowReady
    EndFunction
    Function Set(bool v)
        WindowReady = v
    EndFunction
EndProperty
int Property PWindowPolls
    int Function Get()
        return WindowPolls
    EndFunction
    Function Set(int v)
        WindowPolls = v
    EndFunction
EndProperty
string Property PWindowNote
    string Function Get()
        return WindowNote
    EndFunction
    Function Set(string v)
        WindowNote = v
    EndFunction
EndProperty
int Property PWindowKey
    int Function Get()
        return WindowKey
    EndFunction
    Function Set(int v)
        WindowKey = v
    EndFunction
EndProperty
bool Property PPadKeysOn
    bool Function Get()
        return PadKeysOn
    EndFunction
    Function Set(bool v)
        PadKeysOn = v
    EndFunction
EndProperty
int Property PMapSelLayer
    int Function Get()
        return MapSelLayer
    EndFunction
    Function Set(int v)
        MapSelLayer = v
    EndFunction
EndProperty
int Property PMapSelIndex
    int Function Get()
        return MapSelIndex
    EndFunction
    Function Set(int v)
        MapSelIndex = v
    EndFunction
EndProperty
string Property PMapActionKind
    string Function Get()
        return MapActionKind
    EndFunction
    Function Set(string v)
        MapActionKind = v
    EndFunction
EndProperty
string Property PMapActionTarget
    string Function Get()
        return MapActionTarget
    EndFunction
    Function Set(string v)
        MapActionTarget = v
    EndFunction
EndProperty
string Property PMapLoggedSource
    string Function Get()
        return MapLoggedSource
    EndFunction
    Function Set(string v)
        MapLoggedSource = v
    EndFunction
EndProperty
int Property PCommanderNow
    int Function Get()
        return CommanderNow
    EndFunction
    Function Set(int v)
        CommanderNow = v
    EndFunction
EndProperty
int Property PGarrisonIndex
    int Function Get()
        return GarrisonIndex
    EndFunction
    Function Set(int v)
        GarrisonIndex = v
    EndFunction
EndProperty
int Property PSpyMissionNow
    int Function Get()
        return SpyMissionNow
    EndFunction
    Function Set(int v)
        SpyMissionNow = v
    EndFunction
EndProperty
int Property PSpyTargetPage Auto Hidden
string[] Property PSpyTargets
    string[] Function Get()
        return SpyTargets
    EndFunction
    Function Set(string[] v)
        SpyTargets = v
    EndFunction
EndProperty
int Property PSpyTargetIndex
    int Function Get()
        return SpyTargetIndex
    EndFunction
    Function Set(int v)
        SpyTargetIndex = v
    EndFunction
EndProperty
int Property PSpyAgentRow
    int Function Get()
        return SpyAgentRow
    EndFunction
    Function Set(int v)
        SpyAgentRow = v
    EndFunction
EndProperty
int Property PSpyAgentPick
    int Function Get()
        return SpyAgentPick
    EndFunction
    Function Set(int v)
        SpyAgentPick = v
    EndFunction
EndProperty
string Property PReliefAdviceKey
    string Function Get()
        return ReliefAdviceKey
    EndFunction
    Function Set(string v)
        ReliefAdviceKey = v
    EndFunction
EndProperty
int Property PReliefOfficer
    int Function Get()
        return ReliefOfficer
    EndFunction
    Function Set(int v)
        ReliefOfficer = v
    EndFunction
EndProperty
int Property PSoldierIndex
    int Function Get()
        return SoldierIndex
    EndFunction
    Function Set(int v)
        SoldierIndex = v
    EndFunction
EndProperty
int Property PDutyIndex
    int Function Get()
        return DutyIndex
    EndFunction
    Function Set(int v)
        DutyIndex = v
    EndFunction
EndProperty
int Property PRecordSkip
    int Function Get()
        return RecordSkip
    EndFunction
    Function Set(int v)
        RecordSkip = v
    EndFunction
EndProperty
string Property PCampNode
    string Function Get()
        return CampNode
    EndFunction
    Function Set(string v)
        CampNode = v
    EndFunction
EndProperty
ObjectReference Property PCampAnchor
    ObjectReference Function Get()
        return CampAnchor
    EndFunction
    Function Set(ObjectReference v)
        CampAnchor = v
    EndFunction
EndProperty
ObjectReference[] Property PCampPieces
    ObjectReference[] Function Get()
        return CampPieces
    EndFunction
    Function Set(ObjectReference[] v)
        CampPieces = v
    EndFunction
EndProperty
Actor[] Property PCampMen
    Actor[] Function Get()
        return CampMen
    EndFunction
    Function Set(Actor[] v)
        CampMen = v
    EndFunction
EndProperty
float Property PCampX
    float Function Get()
        return CampX
    EndFunction
    Function Set(float v)
        CampX = v
    EndFunction
EndProperty
float Property PCampY
    float Function Get()
        return CampY
    EndFunction
    Function Set(float v)
        CampY = v
    EndFunction
EndProperty
string Property PPlaceShown
    string Function Get()
        return PlaceShown
    EndFunction
    Function Set(string v)
        PlaceShown = v
    EndFunction
EndProperty
int Property PPlaceStageShown
    int Function Get()
        return PlaceStageShown
    EndFunction
    Function Set(int v)
        PlaceStageShown = v
    EndFunction
EndProperty
int Property PPlaceOwnerShown
    int Function Get()
        return PlaceOwnerShown
    EndFunction
    Function Set(int v)
        PlaceOwnerShown = v
    EndFunction
EndProperty
ObjectReference Property PPlaceAnchor
    ObjectReference Function Get()
        return PlaceAnchor
    EndFunction
    Function Set(ObjectReference v)
        PlaceAnchor = v
    EndFunction
EndProperty
ObjectReference[] Property PPlacePieces
    ObjectReference[] Function Get()
        return PlacePieces
    EndFunction
    Function Set(ObjectReference[] v)
        PlacePieces = v
    EndFunction
EndProperty
Actor[] Property PPlaceMen
    Actor[] Function Get()
        return PlaceMen
    EndFunction
    Function Set(Actor[] v)
        PlaceMen = v
    EndFunction
EndProperty
string Property PAgentZone
    string Function Get()
        return AgentZone
    EndFunction
    Function Set(string v)
        AgentZone = v
    EndFunction
EndProperty
Actor Property PAgentActor
    Actor Function Get()
        return AgentActor
    EndFunction
    Function Set(Actor v)
        AgentActor = v
    EndFunction
EndProperty
ObjectReference Property PBarricadeAnchor
    ObjectReference Function Get()
        return BarricadeAnchor
    EndFunction
    Function Set(ObjectReference v)
        BarricadeAnchor = v
    EndFunction
EndProperty
ObjectReference[] Property PBarricadePieces
    ObjectReference[] Function Get()
        return BarricadePieces
    EndFunction
    Function Set(ObjectReference[] v)
        BarricadePieces = v
    EndFunction
EndProperty
bool Property PSettlersCharged
    bool Function Get()
        return SettlersCharged
    EndFunction
    Function Set(bool v)
        SettlersCharged = v
    EndFunction
EndProperty
int Property PBarricadeHeldCount
    int Function Get()
        return BarricadeHeldCount
    EndFunction
    Function Set(int v)
        BarricadeHeldCount = v
    EndFunction
EndProperty
string[] Property PSiteIds
    string[] Function Get()
        return SiteIds
    EndFunction
    Function Set(string[] v)
        SiteIds = v
    EndFunction
EndProperty
int Property PSiteIndex
    int Function Get()
        return SiteIndex
    EndFunction
    Function Set(int v)
        SiteIndex = v
    EndFunction
EndProperty
int Property PChosenTier
    int Function Get()
        return ChosenTier
    EndFunction
    Function Set(int v)
        ChosenTier = v
    EndFunction
EndProperty
ObjectReference[] Property PSetRefs
    ObjectReference[] Function Get()
        return SetRefs
    EndFunction
    Function Set(ObjectReference[] v)
        SetRefs = v
    EndFunction
EndProperty
Actor[] Property PSetSoldiers
    Actor[] Function Get()
        return SetSoldiers
    EndFunction
    Function Set(Actor[] v)
        SetSoldiers = v
    EndFunction
EndProperty
Actor[] Property PSetCorpses
    Actor[] Function Get()
        return SetCorpses
    EndFunction
    Function Set(Actor[] v)
        SetCorpses = v
    EndFunction
EndProperty
string Property PSetNode
    string Function Get()
        return SetNode
    EndFunction
    Function Set(string v)
        SetNode = v
    EndFunction
EndProperty
int Property PSetStage
    int Function Get()
        return SetStage
    EndFunction
    Function Set(int v)
        SetStage = v
    EndFunction
EndProperty
string Property PSetFaction
    string Function Get()
        return SetFaction
    EndFunction
    Function Set(string v)
        SetFaction = v
    EndFunction
EndProperty
ObjectReference Property PSetAnchor
    ObjectReference Function Get()
        return SetAnchor
    EndFunction
    Function Set(ObjectReference v)
        SetAnchor = v
    EndFunction
EndProperty
ObjectReference Property PSetCursor
    ObjectReference Function Get()
        return SetCursor
    EndFunction
    Function Set(ObjectReference v)
        SetCursor = v
    EndFunction
EndProperty
float Property PTickX
    float Function Get()
        return TickX
    EndFunction
    Function Set(float v)
        TickX = v
    EndFunction
EndProperty
float Property PTickY
    float Function Get()
        return TickY
    EndFunction
    Function Set(float v)
        TickY = v
    EndFunction
EndProperty
float Property PMapX
    float Function Get()
        return MapX
    EndFunction
    Function Set(float v)
        MapX = v
    EndFunction
EndProperty
float Property PMapY
    float Function Get()
        return MapY
    EndFunction
    Function Set(float v)
        MapY = v
    EndFunction
EndProperty
float Property PTickZ
    float Function Get()
        return TickZ
    EndFunction
    Function Set(float v)
        TickZ = v
    EndFunction
EndProperty
bool Property PTickOutdoors
    bool Function Get()
        return TickOutdoors
    EndFunction
    Function Set(bool v)
        TickOutdoors = v
    EndFunction
EndProperty
int Property PTickLocSeq
    int Function Get()
        return TickLocSeq
    EndFunction
    Function Set(int v)
        TickLocSeq = v
    EndFunction
EndProperty
int Property PZoneSweepTicks
    int Function Get()
        return ZoneSweepTicks
    EndFunction
    Function Set(int v)
        ZoneSweepTicks = v
    EndFunction
EndProperty
bool Property PArtillerySeeded
    bool Function Get()
        return ArtillerySeeded
    EndFunction
    Function Set(bool v)
        ArtillerySeeded = v
    EndFunction
EndProperty
Actor[] Property PYardVanilla
    Actor[] Function Get()
        return YardVanilla
    EndFunction
    Function Set(Actor[] v)
        YardVanilla = v
    EndFunction
EndProperty
Actor Property PThePlayer
    Actor Function Get()
        return ThePlayer
    EndFunction
    Function Set(Actor v)
        ThePlayer = v
    EndFunction
EndProperty
int Property PDistantLoggedAt
    int Function Get()
        return DistantLoggedAt
    EndFunction
    Function Set(int v)
        DistantLoggedAt = v
    EndFunction
EndProperty
ObjectReference Property PDistantCursor
    ObjectReference Function Get()
        return DistantCursor
    EndFunction
    Function Set(ObjectReference v)
        DistantCursor = v
    EndFunction
EndProperty
ObjectReference Property PDistantSmoke
    ObjectReference Function Get()
        return DistantSmoke
    EndFunction
    Function Set(ObjectReference v)
        DistantSmoke = v
    EndFunction
EndProperty
int Property PDistantSmokeTicks
    int Function Get()
        return DistantSmokeTicks
    EndFunction
    Function Set(int v)
        DistantSmokeTicks = v
    EndFunction
EndProperty
ObjectReference Property PDistantPlume
    ObjectReference Function Get()
        return DistantPlume
    EndFunction
    Function Set(ObjectReference v)
        DistantPlume = v
    EndFunction
EndProperty
int Property PDistantPlumeTicks
    int Function Get()
        return DistantPlumeTicks
    EndFunction
    Function Set(int v)
        DistantPlumeTicks = v
    EndFunction
EndProperty
ObjectReference Property PDistantVertibird
    ObjectReference Function Get()
        return DistantVertibird
    EndFunction
    Function Set(ObjectReference v)
        DistantVertibird = v
    EndFunction
EndProperty
int Property PDistantVertibirdTicks
    int Function Get()
        return DistantVertibirdTicks
    EndFunction
    Function Set(int v)
        DistantVertibirdTicks = v
    EndFunction
EndProperty
float Property PDistantVertibirdStartX
    float Function Get()
        return DistantVertibirdStartX
    EndFunction
    Function Set(float v)
        DistantVertibirdStartX = v
    EndFunction
EndProperty
float Property PDistantVertibirdStartY
    float Function Get()
        return DistantVertibirdStartY
    EndFunction
    Function Set(float v)
        DistantVertibirdStartY = v
    EndFunction
EndProperty
int Property PDistantQuietTicks
    int Function Get()
        return DistantQuietTicks
    EndFunction
    Function Set(int v)
        DistantQuietTicks = v
    EndFunction
EndProperty
float[] Property PGroundX
    float[] Function Get()
        return GroundX
    EndFunction
    Function Set(float[] v)
        GroundX = v
    EndFunction
EndProperty
float[] Property PGroundY
    float[] Function Get()
        return GroundY
    EndFunction
    Function Set(float[] v)
        GroundY = v
    EndFunction
EndProperty
float[] Property PGroundZ
    float[] Function Get()
        return GroundZ
    EndFunction
    Function Set(float[] v)
        GroundZ = v
    EndFunction
EndProperty
int Property PGroundCount
    int Function Get()
        return GroundCount
    EndFunction
    Function Set(int v)
        GroundCount = v
    EndFunction
EndProperty
float Property PGroundForX
    float Function Get()
        return GroundForX
    EndFunction
    Function Set(float v)
        GroundForX = v
    EndFunction
EndProperty
float Property PGroundForY
    float Function Get()
        return GroundForY
    EndFunction
    Function Set(float v)
        GroundForY = v
    EndFunction
EndProperty
int Property PGunfireLeft
    int Function Get()
        return GunfireLeft
    EndFunction
    Function Set(int v)
        GunfireLeft = v
    EndFunction
EndProperty
bool Property PGunfireGunners
    bool Function Get()
        return GunfireGunners
    EndFunction
    Function Set(bool v)
        GunfireGunners = v
    EndFunction
EndProperty
ObjectReference Property PGunfireSpot
    ObjectReference Function Get()
        return GunfireSpot
    EndFunction
    Function Set(ObjectReference v)
        GunfireSpot = v
    EndFunction
EndProperty
string[] Property POwnPostIds
    string[] Function Get()
        return OwnPostIds
    EndFunction
    Function Set(string[] v)
        OwnPostIds = v
    EndFunction
EndProperty
int Property POwnPostIndex
    int Function Get()
        return OwnPostIndex
    EndFunction
    Function Set(int v)
        OwnPostIndex = v
    EndFunction
EndProperty
bool Property PMarkerPending
    bool Function Get()
        return MarkerPending
    EndFunction
    Function Set(bool v)
        MarkerPending = v
    EndFunction
EndProperty
bool Property PPendingDailyReport
    bool Function Get()
        return PendingDailyReport
    EndFunction
    Function Set(bool v)
        PendingDailyReport = v
    EndFunction
EndProperty
string[] Property PPendingBoxes
    string[] Function Get()
        return PendingBoxes
    EndFunction
    Function Set(string[] v)
        PendingBoxes = v
    EndFunction
EndProperty
int[] Property PPendingZoneAttacks
    int[] Function Get()
        return PendingZoneAttacks
    EndFunction
    Function Set(int[] v)
        PendingZoneAttacks = v
    EndFunction
EndProperty
float[] Property PPendingZoneChances
    float[] Function Get()
        return PendingZoneChances
    EndFunction
    Function Set(float[] v)
        PendingZoneChances = v
    EndFunction
EndProperty
float[] Property PPendingZoneHours
    float[] Function Get()
        return PendingZoneHours
    EndFunction
    Function Set(float[] v)
        PendingZoneHours = v
    EndFunction
EndProperty
string[] Property PPendingSettleAttacks
    string[] Function Get()
        return PendingSettleAttacks
    EndFunction
    Function Set(string[] v)
        PendingSettleAttacks = v
    EndFunction
EndProperty
float[] Property PPendingSettleChances
    float[] Function Get()
        return PendingSettleChances
    EndFunction
    Function Set(float[] v)
        PendingSettleChances = v
    EndFunction
EndProperty
float[] Property PPendingSettleHours
    float[] Function Get()
        return PendingSettleHours
    EndFunction
    Function Set(float[] v)
        PendingSettleHours = v
    EndFunction
EndProperty
ObjectReference Property POrderMarker
    ObjectReference Function Get()
        return OrderMarker
    EndFunction
    Function Set(ObjectReference v)
        OrderMarker = v
    EndFunction
EndProperty
ObjectReference[] Property PArmyMarkers
    ObjectReference[] Function Get()
        return ArmyMarkers
    EndFunction
    Function Set(ObjectReference[] v)
        ArmyMarkers = v
    EndFunction
EndProperty
float[] Property PArmyMarkerX
    float[] Function Get()
        return ArmyMarkerX
    EndFunction
    Function Set(float[] v)
        ArmyMarkerX = v
    EndFunction
EndProperty
float[] Property PArmyMarkerY
    float[] Function Get()
        return ArmyMarkerY
    EndFunction
    Function Set(float[] v)
        ArmyMarkerY = v
    EndFunction
EndProperty
bool[] Property PArmySlotOn
    bool[] Function Get()
        return ArmySlotOn
    EndFunction
    Function Set(bool[] v)
        ArmySlotOn = v
    EndFunction
EndProperty
int Property PArmyShownLast
    int Function Get()
        return ArmyShownLast
    EndFunction
    Function Set(int v)
        ArmyShownLast = v
    EndFunction
EndProperty
Location Property PShownTargetLocation
    Location Function Get()
        return ShownTargetLocation
    EndFunction
    Function Set(Location v)
        ShownTargetLocation = v
    EndFunction
EndProperty
ObjectReference Property PRoadLootCursor
    ObjectReference Function Get()
        return RoadLootCursor
    EndFunction
    Function Set(ObjectReference v)
        RoadLootCursor = v
    EndFunction
EndProperty
ObjectReference[] Property PTransitLockers
    ObjectReference[] Function Get()
        return TransitLockers
    EndFunction
    Function Set(ObjectReference[] v)
        TransitLockers = v
    EndFunction
EndProperty
bool Property PDefendCastleDone
    bool Function Get()
        return DefendCastleDone
    EndFunction
    Function Set(bool v)
        DefendCastleDone = v
    EndFunction
EndProperty
int[] Property PTransitConvoyIds
    int[] Function Get()
        return TransitConvoyIds
    EndFunction
    Function Set(int[] v)
        TransitConvoyIds = v
    EndFunction
EndProperty
int Property PGunfireFactionCode
    int Function Get()
        return GunfireFactionCode
    EndFunction
    Function Set(int v)
        GunfireFactionCode = v
    EndFunction
EndProperty
float Property PGunfireBattleX
    float Function Get()
        return GunfireBattleX
    EndFunction
    Function Set(float v)
        GunfireBattleX = v
    EndFunction
EndProperty
float Property PGunfireBattleY
    float Function Get()
        return GunfireBattleY
    EndFunction
    Function Set(float v)
        GunfireBattleY = v
    EndFunction
EndProperty
float Property PGunfireBattleZ
    float Function Get()
        return GunfireBattleZ
    EndFunction
    Function Set(float v)
        GunfireBattleZ = v
    EndFunction
EndProperty
ObjectReference Property PDistantShooter
    ObjectReference Function Get()
        return DistantShooter
    EndFunction
    Function Set(ObjectReference v)
        DistantShooter = v
    EndFunction
EndProperty
ObjectReference Property PArtillerySkyMarker
    ObjectReference Function Get()
        return ArtillerySkyMarker
    EndFunction
    Function Set(ObjectReference v)
        ArtillerySkyMarker = v
    EndFunction
EndProperty
ObjectReference Property PFlareMarker
    ObjectReference Function Get()
        return FlareMarker
    EndFunction
    Function Set(ObjectReference v)
        FlareMarker = v
    EndFunction
EndProperty
float Property PLastPostFlareTime
    float Function Get()
        return LastPostFlareTime
    EndFunction
    Function Set(float v)
        LastPostFlareTime = v
    EndFunction
EndProperty
int Property PEnvWeather
    int Function Get()
        return EnvWeather
    EndFunction
    Function Set(int v)
        EnvWeather = v
    EndFunction
EndProperty
bool Property PRadioFreedomOn
    bool Function Get()
        return RadioFreedomOn
    EndFunction
    Function Set(bool v)
        RadioFreedomOn = v
    EndFunction
EndProperty
bool Property PCampLightsOn
    bool Function Get()
        return CampLightsOn
    EndFunction
    Function Set(bool v)
        CampLightsOn = v
    EndFunction
EndProperty
float Property PLastRadioCueTime
    float Function Get()
        return LastRadioCueTime
    EndFunction
    Function Set(float v)
        LastRadioCueTime = v
    EndFunction
EndProperty
int[] Property PFlagSwapKeys
    int[] Function Get()
        return FlagSwapKeys
    EndFunction
    Function Set(int[] v)
        FlagSwapKeys = v
    EndFunction
EndProperty
ObjectReference[] Property PFlagSwapOrig
    ObjectReference[] Function Get()
        return FlagSwapOrig
    EndFunction
    Function Set(ObjectReference[] v)
        FlagSwapOrig = v
    EndFunction
EndProperty
ObjectReference[] Property PFlagSwapClean
    ObjectReference[] Function Get()
        return FlagSwapClean
    EndFunction
    Function Set(ObjectReference[] v)
        FlagSwapClean = v
    EndFunction
EndProperty
bool[] Property PFlagSwapIsSwap
    bool[] Function Get()
        return FlagSwapIsSwap
    EndFunction
    Function Set(bool[] v)
        FlagSwapIsSwap = v
    EndFunction
EndProperty
bool[] Property PFlagSwapDressed
    bool[] Function Get()
        return FlagSwapDressed
    EndFunction
    Function Set(bool[] v)
        FlagSwapDressed = v
    EndFunction
EndProperty
bool Property PFlagSwapInterior
    bool Function Get()
        return FlagSwapInterior
    EndFunction
    Function Set(bool v)
        FlagSwapInterior = v
    EndFunction
EndProperty
Cell Property PFlagSwapCell
    Cell Function Get()
        return FlagSwapCell
    EndFunction
    Function Set(Cell v)
        FlagSwapCell = v
    EndFunction
EndProperty
float[] Property PMarchWaypoints
    float[] Function Get()
        if !MarchWaypoints
            MarchWaypoints = new float[0]
        endif
        return MarchWaypoints
    EndFunction
    Function Set(float[] v)
        MarchWaypoints = v
    EndFunction
EndProperty
int Property PMarchWaypointIndex
    int Function Get()
        return MarchWaypointIndex
    EndFunction
    Function Set(int v)
        MarchWaypointIndex = v
    EndFunction
EndProperty
float Property PMarchLastX
    float Function Get()
        return MarchLastX
    EndFunction
    Function Set(float v)
        MarchLastX = v
    EndFunction
EndProperty
float Property PMarchLastY
    float Function Get()
        return MarchLastY
    EndFunction
    Function Set(float v)
        MarchLastY = v
    EndFunction
EndProperty
int Property PMarchStalls
    int Function Get()
        return MarchStalls
    EndFunction
    Function Set(int v)
        MarchStalls = v
    EndFunction
EndProperty
bool Property PMarchCrowded  ; the column's men are in the walking collection already
    bool Function Get()
        return MarchCrowded
    EndFunction
    Function Set(bool v)
        MarchCrowded = v
    EndFunction
EndProperty
RefCollectionAlias Property PMarchCrowdCache
    RefCollectionAlias Function Get()
        return MarchCrowdCache
    EndFunction
    Function Set(RefCollectionAlias v)
        MarchCrowdCache = v
    EndFunction
EndProperty
Actor[] Property PCrewMen
    Actor[] Function Get()
        if !CrewMen
            CrewMen = new Actor[0]
        endif
        return CrewMen
    EndFunction
    Function Set(Actor[] v)
        CrewMen = v
    EndFunction
EndProperty
ObjectReference[] Property PCrewProps
    ObjectReference[] Function Get()
        if !CrewProps
            CrewProps = new ObjectReference[0]
        endif
        return CrewProps
    EndFunction
    Function Set(ObjectReference[] v)
        CrewProps = v
    EndFunction
EndProperty
ObjectReference[] Property PCrewSpots
    ObjectReference[] Function Get()
        if !CrewSpots
            CrewSpots = new ObjectReference[0]
        endif
        return CrewSpots
    EndFunction
    Function Set(ObjectReference[] v)
        CrewSpots = v
    EndFunction
EndProperty
int Property PCrewUnsnapped
    int Function Get()
        return CrewUnsnapped
    EndFunction
    Function Set(int v)
        CrewUnsnapped = v
    EndFunction
EndProperty
string Property PCrewSite
    string Function Get()
        return CrewSite
    EndFunction
    Function Set(string v)
        CrewSite = v
    EndFunction
EndProperty
string Property PCrewKey
    string Function Get()
        return CrewKey
    EndFunction
    Function Set(string v)
        CrewKey = v
    EndFunction
EndProperty
string[] Property PPlaceIds
    string[] Function Get()
        if !PlaceIds
            PlaceIds = new string[0]
        endif
        return PlaceIds
    EndFunction
    Function Set(string[] v)
        PlaceIds = v
    EndFunction
EndProperty
int Property PPlaceIndex
    int Function Get()
        return PlaceIndex
    EndFunction
    Function Set(int v)
        PlaceIndex = v
    EndFunction
EndProperty
int Property PPlaceItem
    int Function Get()
        return PlaceItem
    EndFunction
    Function Set(int v)
        PlaceItem = v
    EndFunction
EndProperty
bool Property PPlaceInside
    bool Function Get()
        return PlaceInside
    EndFunction
    Function Set(bool v)
        PlaceInside = v
    EndFunction
EndProperty
string Property PStatusPath
    string Function Get()
        return StatusPath
    EndFunction
    Function Set(string v)
        StatusPath = v
    EndFunction
EndProperty
string Property PStatusText
    string Function Get()
        return StatusText
    EndFunction
    Function Set(string v)
        StatusText = v
    EndFunction
EndProperty
bool Property PStatusLoading
    bool Function Get()
        return StatusLoading
    EndFunction
    Function Set(bool v)
        StatusLoading = v
    EndFunction
EndProperty

; F4SE UI.Load's answer for the HUD status bar (DPLCStatus.swf, Restore3D.UpdateStatus).
Function OnStatusLoaded(bool abSuccess, string asMenuName, string asSourceVar, string asDestVar, string asAssetPath)
    StatusLoading = false
    StatusText = ""
    if abSuccess
        StatusPath = asDestVar + ".WorkshopBase_mc"
        Var[] color = new Var[1]
        color[0] = DPLC:Plugin.HudColor() as float
        UI.Invoke("HUDMenu", StatusPath + ".SetColor", color)
        DPLC:Plugin.NoteDiagnostic("Status bar loaded at " + StatusPath)
    else
        StatusPath = ""
        DPLC:Plugin.NoteDiagnostic("Status bar did not load")
    endif
EndFunction
Cell Property PIntPostCell
    Cell Function Get()
        return IntPostCell
    EndFunction
    Function Set(Cell v)
        IntPostCell = v
    EndFunction
EndProperty
ObjectReference[] Property PIntPostPieces
    ObjectReference[] Function Get()
        if !IntPostPieces
            IntPostPieces = new ObjectReference[0]
        endif
        return IntPostPieces
    EndFunction
    Function Set(ObjectReference[] v)
        IntPostPieces = v
    EndFunction
EndProperty
Actor[] Property PIntPostMen
    Actor[] Function Get()
        if !IntPostMen
            IntPostMen = new Actor[0]
        endif
        return IntPostMen
    EndFunction
    Function Set(Actor[] v)
        IntPostMen = v
    EndFunction
EndProperty
Actor[] Property PDefendAllies
    Actor[] Function Get()
        if !DefendAllies
            DefendAllies = new Actor[0]
        endif
        return DefendAllies
    EndFunction
    Function Set(Actor[] v)
        DefendAllies = v
    EndFunction
EndProperty
bool AgentMarkerOn = true  ; the Agents tab switch: a marker on our agent while he is out
bool Property PAgentMarkerOn
    bool Function Get()
        return AgentMarkerOn
    EndFunction
    Function Set(bool v)
        AgentMarkerOn = v
    EndFunction
EndProperty
ObjectReference Property PAgentMoveGoal
    ObjectReference Function Get()
        return AgentMoveGoal
    EndFunction
    Function Set(ObjectReference v)
        AgentMoveGoal = v
    EndFunction
EndProperty
float Property PAgentNextMoveAt
    float Function Get()
        return AgentNextMoveAt
    EndFunction
    Function Set(float v)
        AgentNextMoveAt = v
    EndFunction
EndProperty
int Property PAgentMoveAngle
    int Function Get()
        return AgentMoveAngle
    EndFunction
    Function Set(int v)
        AgentMoveAngle = v
    EndFunction
EndProperty
int[] Property PFleeTicks
    int[] Function Get()
        return FleeTicks
    EndFunction
    Function Set(int[] v)
        FleeTicks = v
    EndFunction
EndProperty

Event OnQuestInit()
    RunningVersion = QUEST_VERSION
    RegisterForRemoteEvent(DPLC:WorldData.Me(self), "OnPlayerLoadGame")
    if ActiveSOS != 0 && SOSMarker
        ; Restarted by an update (RestartForUpdate): stopping cleared the alias and objective.
        SOSAlias.ForceRefTo(SOSMarker)
        SetObjectiveDisplayed(SOS_OBJECTIVE, true, false)
    endif
    DPLC:WorldData.Boot(self)
EndEvent

Event Actor.OnPlayerLoadGame(Actor akSender)
    if RunningVersion != QUEST_VERSION
        RestartForUpdate()
        return  ; OnQuestInit boots it again
    endif
    DPLC:WorldData.Boot(self)
EndEvent

Function RestartForUpdate()
    Debug.Trace("DPLC: quest version " + RunningVersion + " -> " + QUEST_VERSION + ", restarting DPLC_Controller")
    CancelTimer(TickTimer)
    DPLC:WorldData.ClearSpawned(self)  ; while the lists of what was placed are still here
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

Event OnTimer(int aiTimerID)
    if aiTimerID == GUNFIRE_TIMER
        DPLC:DistantFX.FireDistantShot(self)
        return
    elseif aiTimerID == WINDOW_TIMER || aiTimerID == WINDOW_CHECK_TIMER
        DPLC:CommandWindow.WindowTimer(self, aiTimerID)
        return
    elseif aiTimerID != TickTimer
        return
    endif
    ; Recruiting is refreshed once a minute, and always before the simulation catches
    ; up on a jump in game time (waiting, sleeping, fast travel, the first tick after a
    ; load): otherwise those hours would be simulated with the old settlement count.
    ; Each part is timed (DPLC.log "Perf": a slow tick at once, a summary each minute).
    DPLC:Plugin.PerfStart()
    DPLC:WorldData.ReadPlayerSpot(self)
    EnvTicks -= 1
    if EnvTicks <= 0
        DPLC:AmbientWorld3D.SyncEnvironmentTick(self)
        EnvTicks = 6
    endif
    DPLC:Plugin.PerfMark("Env")
    float gameTime = Utility.GetCurrentGameTime()
    TicksToRecruit -= 1
    if TicksToRecruit <= 0 || (gameTime - LastTickGameTime) * 24.0 > 0.5
        DPLC:WorldData.UpdateRecruitment(self)
        DPLC:Plugin.PerfMark("minute")  ; recruiting (timed apart: ~800 ms once a minute, 2026-11-21)
        DPLC:SettlementWar.CheckVacantLairs(self)
        TicksToRecruit = RECRUIT_EVERY_TICKS
        DPLC:Plugin.PerfMark("minuteLairs")
        DPLC:Watch.Shift(self)
        DPLC:Plugin.PerfMark("minuteWatch")
    endif
    LastTickGameTime = gameTime
    if TicksToRecruit == RECRUIT_EVERY_TICKS && Game.IsPluginInstalled("YouAndWhatArmy2.esm")
        DPLC:WorldData.ScanFootholds(self)
    endif
    DPLC:ArmyLink.BeforeAdvance(self)
    DPLC:Plugin.Advance(gameTime)
    DPLC:Plugin.PerfMark("Advance")
    DPLC:Events.ProcessEvents(self)
    if !UI.IsMenuOpen(WINDOW_MENU)
        DPLC:SettlementWar.FlushPendingPopups(self)
    endif
    DPLC:Plugin.PerfMark("Events")
    DPLC:Events.UpdateActiveSOS(self)
    DPLC:Plugin.PerfMark("SOS")
    DPLC:SettlementWar.CheckLairs(self)
    DPLC:Plugin.PerfMark("Lairs")
    Actor tickPlayer = DPLC:WorldData.Me(self)
    if TickOutdoors && Battle3DId == 0
        DPLC:SettlementWar.CheckAreaClear(self, tickPlayer)
    endif
    DPLC:Plugin.PerfMark("AreaClear")
    DPLC:Events.CheckRoadLoot(self)
    DPLC:Plugin.PerfMark("RoadLoot")
    DPLC:SettlementWar.CheckSweep(self)
    DPLC:Plugin.PerfMark("Sweep")
    DPLC:SettlementWar.CheckOccupied(self)
    DPLC:Plugin.PerfMark("Occupied")
    DPLC:SettlementWar.CheckDefense(self)
    DPLC:SettlementWar.CheckZoneDefense(self)
    DPLC:Plugin.PerfMark("Defense")
    DPLC:Checkpoints3D.CheckAutoCheckpoint(self)
    DPLC:Plugin.PerfMark("AutoCheckpoint")
    DPLC:HolotapeUI.CheckSupplyRuns(self)
    DPLC:Plugin.PerfMark("SupplyRuns")
    DPLC:ArmyLink.CheckOccupiers(self)
    DPLC:Checkpoints3D.CheckCheckpointSet(self)
    DPLC:Plugin.PerfMark("CheckpointSet")
    DPLC:AmbientWorld3D.CheckMarchers(self)
    DPLC:Plugin.PerfMark("Marchers")
    DPLC:HolotapeUI.UpdateArmyMarkers(self)
    DPLC:Plugin.PerfMark("ArmyMarkers")
    DPLC:AmbientWorld3D.CheckHeldSectors(self)
    DPLC:Plugin.PerfMark("HeldSectors")
    DPLC:Plugin.RefreshSoldierNames()  ; a promotion shows over his head at once
    DPLC:Plugin.PerfMark("SoldierNames")
    FlagTicks -= 1
    bool restorePass = FlagTicks <= 0 || FlagLocSeq != TickLocSeq
    if restorePass
        FlagTicks = 3
        if DPLC:AmbientWorld3D.CheckCapturedFlags(self)
            FlagTicks = 1  ; more to put up or take away: again on the next tick
        endif
        FlagLocSeq = TickLocSeq
    endif
    DPLC:Plugin.PerfMark("Flags")
    ; the crew where things are being put back: every third tick or on a new place (a flags
    ; pass may come every tick while it has more to do; the crew need not)
    CrewTicks -= 1
    if CrewTicks <= 0 || CrewLocSeq != TickLocSeq
        string previousCrewJob = CrewKey
        DPLC:Restore3D.CheckCrew(self)
        DPLC:Plugin.PerfMark("Crew")
        CrewTicks = 3
        if CrewKey != previousCrewJob && CrewUnsnapped > 0
            CrewTicks = 1  ; verify the new furniture on the next tick
        endif
        CrewLocSeq = TickLocSeq
    endif
    DPLC:AmbientWorld3D.CheckInteriorPost(self)
    DPLC:Plugin.PerfMark("IntPost")
    DPLC:AmbientWorld3D.CheckRearCamps(self)
    DPLC:Plugin.PerfMark("RearCamps")
    DPLC:AmbientWorld3D.CheckPlaces(self)
    DPLC:Plugin.PerfMark("Places")
    DPLC:AmbientWorld3D.CheckDisguisedAgent(self)
    DPLC:Plugin.PerfMark("Agent")
    ; Places found on the way show on the War Map without waiting for it to open: scan in the
    ; background when PlayerSpot() reports a location change, else every 2 minutes.
    float sinceScan = Utility.GetCurrentRealTime() - PLastMarkerScan
    if (TickLocSeq != ScanLocSeq && sinceScan > 10.0) || sinceScan > 120.0 || sinceScan < 0.0
        ScanLocSeq = TickLocSeq
        DPLC:WorldData.ScanMapMarkers(self)
    endif
    DPLC:Battle3D.CheckLyingLow(self)
    DPLC:SettlementWar.CheckRaidWipeOut(self)
    DPLC:Plugin.PerfMark("LyingLow")
    DPLC:Battle3D.CheckBattle3D(self)
    DPLC:Plugin.PerfMark("Battle3D")
    if CmdActor  ; Preston or Ronnie came to the fight (Commander3D)
        DPLC:Commander3D.Watch(self)
        DPLC:Plugin.PerfMark("BattleCommander")
    endif
    if InsideBattle != 0 || !TickOutdoors  ; the player inside an assault's place (Inside3D)
        DPLC:Inside3D.Check(self)
        DPLC:Plugin.PerfMark("Inside3D")
    endif
    DPLC:DistantFX.CheckDistantBattle(self)
    DPLC:Plugin.PerfMark("DistantBattle")
    DPLC:WorldData.CatchUpMentions(self)
    DPLC:Plugin.PerfMark("Place knowledge")
    DPLC:SS2Link.Check(self)
    DPLC:Plugin.PerfMark("SS2")
    DPLC:Plugin.PerfEnd()
    StartTimer(TickSeconds, TickTimer)
EndEvent

; ---------------------------------------------------------------- Quest event & external delegators
Function ScanMapMarkersNow()
    DPLC:WorldData.ScanMapMarkersNow(self)
EndFunction

Event ObjectReference.OnRead(ObjectReference akSender)
    if akSender
        Form readForm = akSender.GetBaseObject()
        if readForm
            int[] readIds = new int[1]
            readIds[0] = readForm.GetFormID()
            DPLC:Plugin.ObserveMentions(1, readIds)
        endif
    endif
EndEvent

Function HoloRun(int aiPage, int aiItem)
    DPLC:HolotapeUI.HoloRun(self, aiPage, aiItem)
EndFunction

Function RunOffNow(Actor akWho, ObjectReference akGoal, float afSpeed, bool abCowed)
    DPLC:MoraleAndCrowd.RunOffNow(self, akWho, akGoal, afSpeed, abCowed)
EndFunction

Function StopRunningNow(Actor akWho)
    DPLC:MoraleAndCrowd.StopRunningNow(self, akWho)
EndFunction

Function TidyFleeCrowdNow()
    DPLC:MoraleAndCrowd.TidyFleeCrowdNow(self)
EndFunction

Function WithdrawStep(Actor akWho, bool abFire)
    DPLC:Battle3D.WithdrawStep(self, akWho, abFire)
EndFunction

Event Actor.OnLocationChange(Actor akSender, Location akOldLoc, Location akNewLoc)
    DPLC:SettlementWar.OnPlayerLocationChange(self, akOldLoc, akNewLoc)
EndEvent

Event OnKeyDown(int aiKeyCode)
    DPLC:CommandWindow.HandleKeyDown(self, aiKeyCode)
EndEvent

Event Actor.OnDeath(Actor akSender, Actor akKiller)
    DPLC:Checkpoints3D.SetSoldierDied(self, akSender, akKiller)  ; an enemy post's soldier
    DPLC:Agents.LeaderDied(self, akSender)  ; a leader our agents found
    DPLC:Agents.AgentDied(self, akSender)   ; our agent fighting for us
EndEvent

Function OnDplcMenu(float afList, float afIndex)
    DPLC:CommandWindow.OnDplcMenu(self, afList, afIndex)
EndFunction

Function OnDplcMenuError(string asError)
    DPLC:CommandWindow.OnDplcMenuError(self, asError)
EndFunction

; ---------------------------------------------------------------- Public APIs (ConvoyCrate / Debug / external)
int Function FillDestinationSlots(string asOrigin)
    return DPLC:WorldData.FillDestinationSlots(self, asOrigin)
EndFunction

Function SetChosenDestination(string asNode)
    DPLC:WorldData.SetChosenDestination(self, asNode)
EndFunction

ObjectReference Function NodeRef(string asNode)
    return DPLC:WorldData.NodeRef(self, asNode)
EndFunction

Function SendSettlers(int aiConvoy, string asHome, Actor[] akSettlers)
    DPLC:Events.SendSettlers(self, aiConvoy, asHome, akSettlers)
EndFunction

Function ClearCheckpointSet(bool abKeepDead = false)
    DPLC:Checkpoints3D.ClearCheckpointSet(self, abKeepDead)
EndFunction

Function CheckCheckpointSet()
    DPLC:Checkpoints3D.CheckCheckpointSet(self)
EndFunction

; ---------------------------------------------------------------- Convoy transit cargo preservation
Function TrackTransit(int aiConvoy, ObjectReference akLocker)
    if !akLocker || aiConvoy <= 0
        return
    endif
    if !TransitConvoyIds || !TransitLockers
        TransitConvoyIds = new int[0]
        TransitLockers = new ObjectReference[0]
    endif
    TransitConvoyIds.Add(aiConvoy)
    TransitLockers.Add(akLocker)
EndFunction

bool Function DeliverTransit(int aiConvoy, string asNode)
    if !TransitConvoyIds || !TransitLockers
        return false
    endif
    int idx = TransitConvoyIds.Find(aiConvoy)
    if idx < 0
        return false
    endif
    ObjectReference locker = TransitLockers[idx]
    TransitConvoyIds.Remove(idx)
    TransitLockers.Remove(idx)
    if locker
        ObjectReference dest = NodeRef(asNode)
        if dest
            locker.RemoveAllItems(dest, true)
        else
            Debug.Trace("DPLC: no destination ref for transit delivery at " + asNode)
        endif
        locker.RemoveAllItems()
        locker.Delete()
    endif
    return true
EndFunction

Function DropTransit(int aiConvoy)
    if !TransitConvoyIds || !TransitLockers
        return
    endif
    int idx = TransitConvoyIds.Find(aiConvoy)
    if idx < 0
        return
    endif
    ObjectReference locker = TransitLockers[idx]
    TransitConvoyIds.Remove(idx)
    TransitLockers.Remove(idx)
    if locker
        locker.RemoveAllItems()
        locker.Delete()
    endif
EndFunction

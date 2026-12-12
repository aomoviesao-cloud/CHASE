Scriptname DPLC:Plugin Native Hidden
{Native functions provided by DPLC.dll (F4SE). Global only; never attach this script. At most 511
 functions: one more and the game marks the class invalid ("overflowed the static count field")
 and every DPLC script stops; new natives go in a second native script then.}

; ---------------------------------------------------------------- lifecycle
bool Function Initialize() global native
bool Function ReloadData() global native
; Pass Utility.GetCurrentGameTime(). The plugin advances by the difference.
Function Advance(float afGameDaysPassed) global native

; ---------------------------------------------------------------- commands
; aiCarrier: 0 = Brahmin, 1 = Robot.
; Returns the convoy id (> 0) or a negative error:
;  -1 unknown node, -2 same node, -3 no route, -4 over capacity,
;  -5 no carriers, -6 empty cargo, -7 origin or destination occupied,
;  -100 plugin data not loaded
int Function Dispatch(string asLabel, string asOrigin, string asDestination, int aiCarrier, int aiCarrierCount, float afEscortPower, Form[] akItems, int[] aiCounts, float afEscortTroops = 0.0, float afEscortSynths = 0.0, float afMorale = 50.0) global native
; Escorts: gear power = weapon damage + armor rating per piece; escort power and
; morale per balance.json ( escort*, morale*); RecruitBonus =
; Minutemen progress 0..1. Synths: a separate pool, produced while SetSynthProduction.
float Function GearPower(Form[] akItems, int[] aiCounts) global native
float Function EscortPower(float afMinutemen, float afSynths, float afSettlers, float afSettlerGear, int aiPlayerLevel, float afProgressBonus, float afGear) global native
float Function EscortMorale(float afMinutemen, float afSynths, float afSettlers, float afSettlerGear, float afProgressBonus, float afGear) global native
float Function RecruitBonus() global native
Function SetSynthProduction(bool abOn) global native
; Quest factions ("brotherhood", "railroad", "institute"): 0 absent, 1 friendly,
; 2 neutral, 3 hostile, 4 destroyed (a remnant fades). Artillery: after Old Guns.
Function SetFactionStanding(string asFaction, int aiStanding) global native
Function SetArtillery(bool abOn) global native
float Function Synths() global native
bool Function CancelConvoy(int aiConvoy) global native
bool Function PlayerEngaged(int aiConvoy) global native
bool Function ResolveByPlayer(int aiConvoy, bool abWon, float afCargoSurvival, bool abCarrierLost = false) global native  ; carrier lost: won, the cargo stays on the road
; Fresh SOS: the player's distance to it (-1 if unknown) and the timescale. The caravan
; then holds for the player's run time x margin x escort strength. Returns the hold
; in game hours, or -1.
float Function SetSOSDistance(int aiConvoy, float afDistance, float afTimeScale) global native

int Function AddCheckpoint(string asNode, float afStrength, float afTroops = 0.0) global native  ; troops from the pool
; Chosen and automatic checkpoints.
; Sites: unheld chokepoints, most dangerous first. Suppliers: the 5 nearest owned,
; unoccupied settlements (they pay the materials together). NextAutoCheckpoints: the
; sites C.H.A.S.E. may build on now, most dangerous first. Tiers by the site's
; danger (balance.json "checkpointTiers"): materials are Fallout4.esm form ids, the
; workbench component and the scrap item the construction convoy carries.
string[] Function CheckpointSites() global native
int Function SiteDanger(string asNode) global native  ; worst Threat Index there, -1 unknown
string[] Function CheckpointSuppliers(string asNode) global native
int Function SiteTier(string asNode) global native  ; -1 unknown
string Function TierName(int aiTier) global native
int Function TierTroops(int aiTier) global native
int[] Function TierComponents(int aiTier) global native
int[] Function TierScraps(int aiTier) global native
int[] Function TierCounts(int aiTier) global native
float Function CheckpointBuildHours() global native
; Construction convoy from the paying settlement: the convoy id, or -(error), 5 = site taken.
; Checkpoint 3D sets (spawned near the player, deleted when he leaves). Stage: 0 none,
; 1 being built, 2 manned, 3 mothballed. Heading: degrees clockwise from north along
; the road. Pieces: Fallout4.esm base forms; offsets x (across), y (along), rot, z each.
string Function NearestCheckpoint(float afX, float afY, float afRadius) global native
int Function CheckpointStage(string asNode) global native
int Function CheckpointTroopsAt(string asNode) global native
int Function CheckpointTierAt(string asNode) global native
float Function NodeHeading(string asNode) global native
int[] Function SetPieceForms(int aiTier, bool abBuilding) global native
float[] Function SetPieceOffsets(int aiTier, bool abBuilding) global native
; Where the set goes, found from the loaded references (the road piece under the node,
; objects kept clear of): [x, y, z, heading, mirrored, pieces, spots, grounded], then per
; spot [x, y] (guards, then the Brahmin). Individual pieces are read with CheckpointSetPiece.
; Enemy posts get their faction's look.
float[] Function PlanCheckpointSet(string asNode, int aiTier, bool abBuilding) global native
float[] Function CheckpointSetPiece(int aiIndex) global native  ; [placed, x, y, heading, form, z, angle X, angle Y]
float[] Function CheckpointSetRanges() global native  ; [spawn, despawn]
int Function CheckpointSoldier(string asFaction) global native  ; Fallout4.esm NPC form id ("" ours)
int[] Function CheckpointDressing(string asFaction) global native  ; its own things round its post (Fallout4.esm)
string Function Plan3DTest(string asSite, float afYaw, bool abShow) global native  ; console test of a place's 3D view
Function Plan3DFlip() global native  ; console: the room view's camera turning the wrong way
bool Function CheckpointIsNest(string asFaction) global native  ; creatures: a nest, no barricades
; Enemy checkpoints. CheckpointStage,
; CheckpointTierAt and CheckpointTroopsAt answer for theirs too.
string Function CheckpointFaction(string asNode) global native  ; "" ours (or none), else e.g. "gunners"
bool Function PostClearedByPlayer(string asNode) global native  ; its soldiers died in 3D: ours now
bool Function ScuttleCheckpoint(string asNode) global native    ; blow up our own post
bool Function AddEnemyPost(string asNode, string asFaction, int aiTier = -1) global native  ; console tests
bool Function WarTight(string asFaction) global native
int Function FactionStandingOf(string asFaction) global native  ; 0 absent, 1 friendly, 2 neutral, 3 hostile, 4 destroyed
bool Function FactionDestroyed(string asFaction) global native
float[] Function ReliefOriginPos(int aiFromZone, string asFaction) global native  ; [x, y] of relief origin (-2 Airport, -3 CIT), empty if unknown
; 3D morale: men who broke and got away regroup in their faction's nearest sector.
int Function EnemyFled(string asFaction, float afX, float afY, int aiMen) global native  ; the sector, -1 none
float Function ConvoyMorale(int aiConvoy) global native  ; 0..100, -1 unknown
float[] Function FactionHome(string asFaction, float afX, float afY) global native  ; its nearest sector [x, y], empty if none
string[] Function OwnCheckpoints(float afX, float afY) global native  ; ours, nearest first
float[] Function BattleSpots() global native  ; [x, y, kind, faction 1 gunners / 2 other] per battle under way
int Function BuildRefusal(string asOrigin, string asSite) global native  ; 0 = it would go (check before paying)
int Function BeginCheckpointPayment() global native
Function EndCheckpointPayment(int aiTicket) global native
int Function DispatchBuild(string asOrigin, string asSite, float afEscortPower, float afMorale, Form[] akItems, int[] aiCounts, bool abAutomatic, int aiTier = -1) global native  ; aiTier < 0: the one the danger recommends
int Function TierCount() global native
; Roadside posts and sites (2026-11-12). RoadsideSite: a node for a post on the road at
; (x, y) (an existing one near, else a new one), "" if no road. SiteInfo = [x, y, z,
; role (0 none, 1 town, 2 base, 3 hospital, 4 factory, 5 foundry, 6 depot, 7 watch),
; stage, owner (0 nobody, 1 us, 2 enemy)]. SitePieces: [form, x, y, rot]... set by hand.
string Function RoadsideSite(float afX, float afY) global native
string[] Function SitesNear(float afX, float afY, float afRadius) global native
float[] Function SiteInfo(string asSite) global native
string Function SiteName(string asSite) global native
string Function SiteOwner(string asSite) global native
float[] Function SitePieces(string asSite) global native
int Function SiteLocationNear(float afX, float afY, float afRadius) global native  ; Fallout4.esm LCTN id of the nearest non-settlement site, 0 if none
; Captives (2026-11-12): enemies who gave up near (x, y) work at the held sector there
; (its index, -1 if none); CaptivesIn: how many work at a sector.
int Function AddCaptives(float afX, float afY, float afCount, string asFaction) global native  ; asFaction: who gave up
float Function CaptivesIn(int aiZone) global native
string Function CaptiveFaction(int aiZone) global native  ; whose people they are ("" none)
Function SetAutoCheckpoints(bool abOn) global native
bool Function AutoCheckpoints() global native
int Function AutoCheckpointCount() global native
string[] Function NextAutoCheckpoints() global native  ; sites to try in order; non-empty starts a day's wait
string[] Function AutoCheckpointPayers(string[] asSites) global native  ; first supplier for each payable site
; Battles in rounds (round 5). Plans: 0 Frontal, 1 Flank, 2 Encircle, 3 Ambush,
; 4 Hit and run, 5 Feigned retreat, 6 Night raid, 7 Barrage, 8 Siege. Operations
; return the battle id (0 = refused). Orders by radio arrive after a delay.
int Function OrderAssault(int aiZone, float afMinutemen, float afSynths, int aiPlan) global native
int Function OrderRaid(int aiZone, float afMinutemen, float afSynths, int aiPlan = 4) global native
int Function SpoilingAttack(int aiZone, float afMinutemen, float afSynths) global native
bool Function SetDefensePlan(int aiZone, int aiPlan) global native
bool Function OrderPlan(int aiBattle, int aiPlan) global native
bool Function OrderRetreat(int aiBattle) global native
bool Function SetPlayerPresent(int aiBattle, bool abPresent) global native
Function SetFieldCommander(int aiCommander) global native  ; 0 none, 1 Preston, 2 Ronnie
bool Function CommanderWounded() global native
bool Function WoundCommander() global native  ; down fighting beside the player in 3D: out for a few days
Function SetOwnedSettlements(string[] asNodes) global native
string Function PlanName(int aiPlan) global native
string Function BattleReport() global native
int Function LatestBattle() global native
; Holotape orders. Kinds: 0 assault, 1 raid (target = sector id), 2 liberation
; (target = occupied settlement node id). Targets come nearest to (afX, afY) first.
string[] Function OrderTargets(int aiKind, float afX, float afY) global native  ; kinds: 0 assault, 1 raid, 2 liberation, 3 enemy post, 4 diversion
int Function SendOrder(int aiKind, string asTarget, float afMinutemen, float afSynths, int aiPlan) global native  ; battle id, 0 refused
; Armies march: the convoy id (> 0), -(battle id) if the
; battle started at once (no settlement to march from), 0 refused.
int Function StartMarch(int aiKind, string asTarget, float afMinutemen, float afSynths, int aiPlan) global native
float Function MarchHoursLeft(int aiConvoy) global native  ; -1 none
bool Function EventMarch(int aiIndex) global native        ; the event's convoy is an army
int[] Function MarchIds() global native                    ; armies on the march
float[] Function ConvoyPosition(int aiConvoy) global native  ; [x, y, z, next x, next y, verified], empty if gone
float[] Function ConvoyWaypoints(int aiConvoy, float afX, float afY, float afZ) global native
string Function MarchLine(int aiConvoy) global native      ; "Army #n to X: men, state, about h"
string Function ConvoyDestination(int aiConvoy) global native  ; node id, "" if gone
string Function MarchTarget(int aiConvoy) global native  ; the order's target id (sector or node), "" if none
int Function MarchKind(int aiConvoy) global native      ; the order's kind (ORDER_*), -1 if none
int Function LairFoundRespawned(string asLair) global native  ; 1 garrison sweeps it, 2 retaken by attack, 0 nothing
float Function ReinforceBattle(int aiBattle, float afMinutemen) global native  ; how many went
int Function Battle3DMax() global native  ; fighters per side in a 3D battle (balance.json)
; War layer 2 (2026-11-11)
string Function DailyReportText() global native
string Function RosterReportText() global native
float[] Function ArmyNumbers() global native  ; [army, reserve, reserve limit, kits, supplies, armed share]
float[] Function LastSalvage() global native  ; [weapons, supplies, recruits, zone]
int Function SendSpy(int aiMission, string asTarget) global native  ; 0 recon .. 5 counter-intel; agent id, 0 refused
float Function SpyChanceNow(int aiMission) global native  ; -1 if no agent is free
string Function SpyMissionName(int aiMission) global native
string[] Function SpyZonesNow() global native
; Agents (the Agents tab, 2026-11-22): from the Castle only; missions 0 scout, 1 burn
; stores, 2 rally settlers, 4 find their leader, 5 hunt their spies (3 is gone).
bool Function SpiesReady() global native
string[] Function SpyTargetsFor(int aiMission) global native
string[] Function SpyAgentRows() global native
float Function EnemySpyLevel() global native
string Function SpyAgentNameIn(string asZone) global native  ; our agent working there now, "" none
bool Function NameIsFemale(string asName) global native  ; a woman's first name (names.json)
bool Function IsLegendaryName(string asName) global native  ; display name carries Legendary prefix
string Function FormatAgentName(string asAgent, string asDisguise) global native  ; "Agent <name> (<disguise>)" without double-wrapping
int Function AgentFaceForm(string asAgent, string asFaction) global native  ; Fallout4.esm NPC of the agent's sex, face by name; 0 none
bool Function SetAgentDisplayName(Actor akActor, string asName) global native  ; the name shown for this actor alone
bool Function AgentFell(string asName) global native  ; our agent killed in a fight the game showed
; Strike / Stay hidden (2026-11-22): row = a row of SpyAgentRows (one per agent out, in order).
int Function ToggleSpyHidden(int aiRow) global native  ; 1 now hidden, 0 now strikes, -1 not in an enemy sector
string Function SpyJobName(int aiRow) global native  ; "Sgt. Rosa Whitfield" for that row of SpyAgentRows
int Function SpyJobRowIn(string asZone) global native  ; the row of our agent in that sector, -1 none
; Defense plans (2026-11-22): [they attacked us 1/0, our plan, their plan, their 3D break share, ours]
float[] Function BattleDefense(int aiBattle) global native
bool Function SetOurDefense(int aiBattle, int aiPlan) global native  ; 0 stand, 1 hold, 2 ambush, 3 fall back, 4 sally, 5 scatter
string Function OurDefenseName(int aiPlan) global native
string[] Function BarrageFrom(int aiBattle) global native  ; [the battery's name, "1" if spotted]
float Function SpyTravelHours(string asZone) global native  ; on foot from the Castle
bool Function SpyHiddenIn(string asZone) global native  ; our agent there stays hidden when we attack
bool Function RecallAgent(int aiZone) global native  ; no leader alive for him to stay with: he comes home
string[] Function MapProvincesBefore() global native  ; the grid as last seen, once: the window plays the change back
; Named soldiers by choice (2026-11-22, save v31): the Soldiers tab, pickers in Agents and Relief.
int Function SendSpyBy(int aiMission, string asTarget, int aiAgent) global native  ; aiAgent 0: the best free one
float Function SpyChanceFor(int aiMission, int aiSoldier) global native  ; -1 if he is not free
int Function SendReliefWith(int aiKind, string asTarget, float afMen, string asFrom, int aiOfficer) global native
float[] Function ReliefAdvice(int aiKind, string asTarget, string asFrom, float afMen) global native  ; [ok, hours left (-1 fighting), win alone, men there, hours to get there, in time, advised men, win with afMen (< 0: the advised)]
string Function ReliefWhere(int aiKind, string asTarget, int aiPart) global native  ; part 0: the convoy's route or the place, 1: who attacks; "" if nothing to help
int[] Function SoldierIds() global native  ; active by rank, captured, the last fallen
string[] Function SoldierRows() global native  ; as SoldierIds; "+ " picked for the next order
string Function SoldierName(int aiId) global native  ; "Sgt. Walter Nash"
bool Function SoldierFree(int aiId) global native
int[] Function FreeSoldierIds() global native
string Function SoldierProfile(int aiId, int aiSkip, int aiLines) global native
string[] Function DutyKeys() global native  ; "front", "g:<sector>", "p:<node>"
string[] Function DutyRows() global native  ; as DutyKeys: the post and who holds it
string Function AppointTo(int aiId, string asKey) global native  ; "" done, else why not
bool Function RelieveSoldier(int aiId) global native
int Function ToggleOrderPick(int aiId) global native  ; 1 picked, 0 not
bool Function IsOrderPick(int aiId) global native  ; picked for the next order
string Function OrderPickNames() global native  ; "" none picked
string Function FrontCommanderName() global native  ; "" nobody
int Function HistoryLength() global native  ; 0 short, 1 long, 2 full
Function SetHistoryLength(int aiLength) global native
; [x, y] where our agent waits: from their place toward the player, clear of their people's ground
float[] Function AgentWaitPoint(int aiZone, float afHeartX, float afHeartY, float afFromX, float afFromY, float afMinOut, float afMaxOut) global native
string Function BattleZoneId(int aiBattle) global native  ; the sector a battle is for, "" none
int[] Function ZoneLeaderRefs(int aiZone) global native  ; Fallout4.esm Boss references, nearest first
bool Function LeaderKilled(int aiZone) global native
; Relief we send (2026-11-22): kind 0 a convoy under ambush, 1 a settlement of ours, 2 a
; sector of ours; from "" (the reserve) or a sector of ours.
string[] Function ReliefTargets(int aiKind) global native
string[] Function ReliefTargetNames(int aiKind, string[] asIds) global native
string[] Function ReliefSources() global native
float Function ReliefMenAt(string asFrom) global native
float Function ReliefHoursTo(int aiKind, string asTarget, string asFrom) global native
int Function SendRelief(int aiKind, string asTarget, float afMen, string asFrom) global native
string[] Function OurReliefRows() global native
Function SetFrontStance(int aiStance) global native  ; 0 off, 1 attack, 2 hold, 3 fall back
int Function FrontStanceNow() global native
Function SetAutoGarrison(bool abOn) global native
bool Function AutoGarrisonOn() global native
; Relief armies, feints, quartermaster (2026-11-11). The quartermaster runs supplies to
; the arsenal (ArsenalNode) by itself: NextSupplyRuns gives the settlements whose run is
; due now; SupplyRunInfo = [escort soldiers, share of each stack kept, hours to the next
; run, arsenal supplies]. ReliefOnWay: enemy men marching to relieve a battle.
Function SetQuartermaster(bool abOn) global native
bool Function QuartermasterOn() global native
string[] Function NextSupplyRuns() global native
float[] Function SupplyRunInfo() global native
string Function ArsenalNode() global native
float Function ReliefOnWay(int aiBattle) global native
float Function EventOurs(int i) global native  ; troops in the event (ours left, or a relief army's men)
string[] Function SoldiersInBattle(int aiBattle) global native
string[] Function RearCampSites() global native  ; our camp nodes, "|", enemy camp nodes
string[] Function GarrisonPlaces() global native  ; held sector ids first, then our settlement node ids
int Function GarrisonSectorCount() global native  ; how many of GarrisonPlaces are sectors
float Function SettlementGarrison(string asNode) global native
int Function HeldZoneNear(float afX, float afY, float afRange) global native  ; a held, garrisoned sector, -1 none
float Function ZoneGarrison(int aiZone) global native   ; soldiers stationed (0 if not ours)
string Function EventNote(int aiIndex) global native     ; a battle round: what happened ("" none)
float[] Function BattlePlanInfo(int aiBattle) global native  ; [plan, planFactor, backfire, artillery, familiarity]
string Function BattleNote(int aiBattle) global native   ; the last round's note
; Sectors left out when another mod owns the place (zones.json "skipWith").
int Function ModGateCount() global native
string Function ModGateFile(int aiIndex) global native
int Function ModGateID(int aiIndex) global native       ; 0 = the plugin itself counts
Function SetModGate(int aiIndex, bool abPresent) global native
float Function ConvoyTroops(int aiConvoy) global native
; Battles fought in 3D: state [x, y, kind, ours, enemy, morale] (empty = over), the
; enemy, taking it (rounds wait), the result (0 left, 1 won, 2 lost, 3 our men ran).
float[] Function BattleState(int aiBattle) global native
; restoring places we hold (2026-12-04)
string Function RestoreHere(float afX, float afY, float afRadius, bool abInterior) global native  ; the held place being restored where he is, "" none
float[] Function RestoreStatus(string asSite) global native  ; [held, next kind, waiting, work 0..1, done/total x4 (flags, boards, lamps, paintings), stock x5 (wood, steel, glass, copper, cloth), on the way, reserve x5, done/total x2 (debris, furniture)]
string Function RestoreName(string asSite) global native
string[] Function RestorePlacesHeld() global native  ; held places with restore things, those at work first
float[] Function RestoreCrewJobs(string asSite, int aiMax) global native  ; [x, y, z, kind] for local work spots
string[] Function RestorePlan(string asSite) global native  ; [walls, streets, items, centre, radius, doors] for the Places page's plan
int Function RestoreOrderThing(bool abInside, int aiIndex, int aiOrder) global native  ; 0 first, 1 leave, 2 again -> state (0 to do, 1 now, 2 back, 3 left, 4 first), -1 none
int[] Function RestoreThing(bool abInside, int aiIndex) global native  ; [kind, state] of a plan / room thing
string Function Interior3DCaption() global native  ; the room open in 3D ("" none)
string Function Interior3DOpenDoor(int aiDoor) global native  ; a plan door clicked: its room in 3D ("" shown, else why not)
string Function Interior3DOpenOutside() global native  ; the plan's place's outside in 3D ("" shown, else why not)
bool Function Interior3DIsOutside() global native  ; the 3D view open is a place's outside
string Function Interior3DSite() global native  ; the place of the 3D view open ("" none)
Function Plan3DClone() global native  ; console: the 3D view's models shown as copies on / off
string Function Plan3DOption(string asName, int aiValue) global native  ; console: deferred / viewport / terrain / lights / copies 0-1, meshes N (next open)
string Function Interior3DFloors() global native  ; the open room: one storey fewer each call, then all -> caption
string Function RestoreCostText(int aiKind) global native  ; "Wood 8, Steel 2": what one more of that kind takes
string Function MapRestoreMarks() global native  ; "x,y,state;" for the War Map (1 at work, 2 waiting, 3 done)
float[] Function BattleScene(int aiBattle) global native  ; [our side heading (< 0 unknown), progress 0..1, ours dead, theirs dead, rounds]; empty if over
bool Function HasLyingLowBattle() global native
string Function BattleFactionOf(int aiBattle) global native
bool Function TakeBattle3D(int aiBattle) global native
bool Function ResolveBattle3D(int aiBattle, float afOursLost, float afEnemyLost, int aiResult) global native
bool Function Battle3DLosses(int aiBattle, float afOursLost, float afEnemyLost) global native  ; the dead since the last call, shown at once
int Function MenKilled(float afX, float afY, float afMen) global native  ; ours killed after a fight: the garrison there, else the pool
bool Function GoInNow(int aiBattle) global native  ; a night raid lying low goes in now (the player opened fire)
string[] Function MapData(int aiKind) global native  ; war map layers: 0 sectors, 1 settlements, 2 battles, 3 on the road, 4 posts
string Function MapInfo(int aiKind, int aiIndex) global native  ; the card of one map item ("Label: value" lines)
string[] Function MapAction(int aiKind, int aiIndex) global native  ; [action, target]: assault, hold, liberate, post, battle; "" none
string Function MapSummary() global native  ; the Commonwealth at a glance
string[] Function MapProvinces() global native  ; who holds the ground: grid, faction names, one row per line
string[] Function MapSites() global native  ; the game's places: "name|x|y|kind|holder|role|stage", 25 a string joined by ';'
bool Function BreakOut(string asZoneId) global native  ; our men cut off there break out: half come home, the sector is lost
string[] Function MapDanger() global native  ; per province row a digit per cell: 0 quiet, 1..3 dangerous (every road is coloured by it)
string[] Function MapLines() global native  ; roads by safety, march arrows, watch rings, 30 a string joined by ';'
int Function SiteCount() global native
int[] Function SiteMarkerIds(int aiStart) global native  ; map marker form IDs (in their plugins) of sites aiStart.. (100 at most), 0 none
string[] Function SiteMarkerFiles(int aiStart) global native  ; the plugin of each, matching SiteMarkerIds
Function SetSitesSeen(int aiStart, int[] aiSeen) global native  ; 1 the Pip-Boy shows it, 0 not
int[] Function SiteLocationIds(int aiStart) global native  ; Location form IDs in Fallout4.esm of sites aiStart.. (100 at most), 0 none
Function SetSitesCleared(int aiStart, int[] aiCleared) global native  ; 1 the game has cleared its Location
int Function LookAtClearedSites() global native  ; cleared places near the player: their people back outdoors? (changed count)
Function SetSitesGone(int aiStart, int[] aiGone) global native  ; 1 its map marker is off (moved on, destroyed): no ground
Function SetNativeGone(string asNative, bool abGone) global native  ; a place's people done away with (Ironsides dead): their places hold nothing
int[] Function SharedBosses() global native  ; leaders (Fallout4.esm) of more than one place
Function SetBossAt(int aiBoss, float afX, float afY, bool abKnown) global native  ; where he is: of his places only the nearest holds ground
int Function FootholdCount() global native  ; camps another mod gives the Minutemen (footholds.json)
int[] Function FootholdEnableIds(int aiStart) global native  ; their enable markers' form IDs in their plugin (100 at most)
string Function FootholdPlugin(int aiIndex) global native
bool Function FootholdOpposite(int aiIndex) global native  ; on while the marker is off
Function SetFootholdsActive(int aiStart, int[] aiActive) global native  ; 1 the camp is there (ours)
bool Function FootholdsRead() global native  ; the camps were read since this load
string[] Function TargetNames(int aiMode, string[] asIds) global native  ; 0 sectors, 1 nodes, 2 enemy posts "Name (faction)"
string[] Function TextLines(string asText, int aiWidth) global native  ; a long text as lines of at most aiWidth characters
string[] Function PlanNames(int[] aiPlans) global native
int Function HudColor() global native  ; the player's HUD colour 0xRRGGBB (Fallout4Prefs.ini)
int Function MenuKey() global native  ; balance.json menuKey: the key that opens the command window, 0 none
float Function ForecastOrder(int aiKind, string asTarget, float afMinutemen, float afSynths, int aiPlan) global native  ; 0..1, -1 refused
int Function EffectiveOrderPlan(int aiKind, string asTarget, int aiPlan) global native  ; Barrage with no guns ready -> Frontal
int[] Function OrderPlans(int aiKind) global native  ; plans that suit this kind of order
string Function OrderProblem(int aiKind, string asTarget, float afMinutemen, float afSynths, int aiPlan) global native  ; "" if fine
string Function PlanBlurb(int aiPlan) global native
; Guns (after Old Guns): shells counted at the artillery node's workbench, reload
; after each shot, half effect with no spotter. GunsLine: "" before Old Guns.
Function SetArtilleryShells(int aiShells) global native
string Function ArtilleryNodeId() global native
string Function GunsLine(int aiKind, string asTarget) global native  ; asTarget "" = in general
int[] Function BattleIds() global native  ; battles under way, oldest first
string Function BattlePlace(int aiBattle) global native  ; node id: settlement, checkpoint or the sector's lair
int Function BattleZone(int aiBattle) global native  ; its sector, -1 if none
string Function BattleLine(int aiBattle) global native
float[] Function ZonePosition(int aiZone) global native      ; [x, y, 0], empty if none
string Function ZoneLocationFile(int aiZone) global native   ; zones.json "location" (sectors with no lair node)
int Function ZoneLocationID(int aiZone) global native
float[] Function BattlePosition(int aiBattle) global native  ; [x, y, 0], empty if none
ObjectReference Function LocationMarker(Location akLoc) global native  ; DO NOT USE: crashes on 1.11.240 (2026-11-08)
int Function NearestZone(float afX, float afY, bool abEnemyOnly) global native
Function AddTroops(float afMinutemen, float afSynths) global native  ; console tests only
Function NoteDiagnostic(string asLine) global native  ; writes "Diag: ..." to DPLC.log
int Function EventBattle(int i) global native
int Function EventBattleKind(int i) global native  ; 0 defense, 1 assault, 2 raid, 3 checkpoint, 4 spoiling, 5 settlement defense, 6 liberation
int Function EventOutcome(int i) global native     ; 0 ongoing, 1 won, 2 lost, 3 routed, 4 withdrew
int Function EventRound(int i) global native
float[] Function EventBattleNumbers(int i) global native  ; [ours, enemy estimate, morale]
bool Function RemoveCheckpoint(int aiCheckpoint) global native
bool Function SetZoneModifier(string asZone, float afModifier) global native
; War layer. Sectors = zones, addressed by index.
bool Function LairCleared(string asLair, bool abDecisive = false) global native  ; takes its sector
bool Function LairRespawned(string asLair) global native  ; held sector: counterattack now
bool Function LairHeld(string asLair) global native
; No man's land: a lair the player cleared himself is held by nobody until an assault
; order walks in (no fight) or the game respawns it (the old owner is back).
; SetFactionPeaceful: the faction is not set against the player (its sectors left out).
bool Function LairEmptied(string asLair) global native
bool Function VacantRetaken(string asLair) global native
string[] Function VacantLairs() global native
; The same for sectors without a lair node. ZoneClearMethod: 0 never, 1 its Location's
; cleared flag, 2 by area (no hostile of its faction left around the centre), 3 lair.
bool Function ZoneEmptied(int aiZone) global native
bool Function ZoneRetaken(int aiZone) global native
int Function ZoneClearMethod(int aiZone) global native
bool Function ZoneVacant(int aiZone) global native
int Function AreaZoneNear(float afX, float afY) global native  ; -1 none
int[] Function VacantZones() global native
; Tick timer: PerfStart, PerfMark(part just finished) after each part, PerfEnd.
float[] Function PlayerSpot() global native
int Function GroupDead(Actor[] akGroup) global native   ; how many are dead, in one call
float[] Function BattleGroupStatus(Actor[] akEnemy, Actor[] akOurs, Actor[] akYard, Actor[] akReserve, ObjectReference akMarker, float afNear) global native
; [convoy alive, guards, living guards, dead guards, dead attackers, living attackers, leader dead, marker x/y/z, same world]
float[] Function SOSGroupStatus(Actor[] akConvoy, Actor[] akAttackers, bool abMarch, ObjectReference akMarker = None) global native
float[] Function GroupFlags(Actor[] akGroup, ObjectReference akRef) global native  ; 2 a man: [flags 1 dead 2 gone 4 disabled 8 same cell 16 fighting, distance]
string[] Function ClearedScan() global native  ; the game's cleared flags of lairs and sectors applied; notes for the player
float[] Function GroupDistances(Actor[] akGroup, ObjectReference akFrom) global native  ; each one's distance, -1 None, -2 dead
int[] Function GroupIdleFar(Actor[] akGroup, ObjectReference akCenter, float afFar) global native  ; indices: alive, not fighting, farther than afFar
float[] Function RefSpot(ObjectReference akRef) global native  ; [x, y, z, real ground there or -1000000, 1 if on a known surface now]
float[] Function SpawnSpots(ObjectReference akCenter, int aiCount, float afSide, float afMin, float afMax) global native  ; [dx0, dy0, ...] clear outdoor offsets
int Function GroupAlive(Actor[] akGroup) global native  ; alive and not disabled  ; [x, y, z, 1 if in the Commonwealth outdoors]
Function PerfStart() global native
Function PerfMark(string asPart) global native
Function PerfEnd() global native
Function SetFactionPeaceful(string asFaction, bool abPeaceful) global native
int Function ZoneCount() global native
string Function ZoneId(int aiZone) global native
string Function ZoneName(int aiZone) global native
string Function ZoneLair(int aiZone) global native
int Function FindZone(string asZone) global native
bool Function ZoneUnderAttack(int aiZone) global native  ; attack coming, not yet fought
bool Function WithdrawZone(int aiZone) global native
bool Function DefendZone(int aiZone) global native  ; the player fights it in 3D
int Function ZoneAttackAtHand() global native  ; the sector whose attack reached it and waits for the player there, -1 none
float Function ZoneAttackers(int aiZone) global native  ; their head count while it is under attack
string[] Function ZoneAttackLines() global native  ; our sectors under attack, a line each (who, how many, when)
bool Function LeaveZoneDefense(int aiZone, float afShare) global native  ; he left, a_share of them dead: the garrison fights the rest
string Function WokenFor() global native  ; the place whose attack woke him from sleep or a wait, once ("" none)
bool Function ResolveZoneBattle(int aiZone, bool abWon, float afGarrisonLost) global native
Function SetRecruitment(int aiSettlements, float afBonus) global native
float Function Manpower() global native
float Function AssignGarrison(int aiZone, float afTroops) global native  ; negative = back to the pool
string Function WarReport() global native
int Function EventZone(int i) global native
bool Function EventFlag(int i) global native
float Function EventHoldHours(int i) global native
float Function EventWinChance(int i) global native
int Function LairCount() global native
string Function LairAt(int aiIndex) global native
; Settlements (by roads.json node id). Occupied only in the simulation: the workshop
; keeps its owner and settlers, but gives no recruits, convoys or supply.
bool Function SettlementOccupied(string asNode) global native
bool Function SettlementUnderAttack(string asNode) global native  ; attack coming, not yet fought
int Function SettlementBattle(string asNode) global native  ; its defence fought in rounds now (battle id), 0 none
int Function OccupiedCount() global native
string Function OccupiedNodeNear(float afX, float afY, float afRadius) global native
string Function SettlementEnemy(string asNode) global native  ; attacking or occupying faction
float Function Occupiers(string asNode) global native
Function SetSettlementDefense(string asNode, float afDefenseRating, float afSettlers) global native
Function SetSettlementHappiness(string asNode, float afHappiness) global native  ; uprising odds
bool Function SettlementUprising(string asNode) global native  ; console tests: the settlers rise now
bool Function SettlementUprisingUnderWay(string asNode) global native  ; its settlers fight the occupiers (a battle)
float Function AssignSettlementGarrison(string asNode, float afTroops) global native  ; negative = back to the pool
bool Function AttackSettlement(string asNode) global native  ; console tests: attack coming now
bool Function WithdrawSettlement(string asNode) global native
int Function OrderLiberation(string asNode, float afMinutemen, float afSynths, int aiPlan) global native  ; battle id, 0 = refused
bool Function DamageOccupiers(string asNode, float afShare) global native  ; 3D fight: share killed, 1 = liberated
; Defend in person: while abPresent the attack waits for ResolveSettlementBattle;
; leaving hands it back to the simulation, weakened by DamageAttackers. On an
; occupied settlement: the player fights its occupiers in 3D (no off-screen uprising).
bool Function PlayerDefendsSettlement(string asNode, bool abPresent) global native
bool Function ResolveSettlementBattle(string asNode, bool abWon) global native
bool Function DamageAttackers(string asNode, float afShare) global native
float Function SettlementAttackers(string asNode) global native  ; enemy troops coming, 0 if none
; Map marker and Location read "<Name> - OCCUPIED"; akMarker = the workshop's myMapMarker.
bool Function MarkOccupied(Location akLoc, ObjectReference akMarker, bool abOccupied) global native  ; true if a name changed
; Lairs taken by an ordered assault: generic enemies are found dead when the player
; walks in (SweepTargets lists them; the caller kills them), then LairSwept.
bool Function LairNeedsSweep(string asLair) global native
bool Function LairSwept(string asLair) global native
int Function SweepPendingCount() global native
bool Function RequestSweep(string asLair) global native  ; console tests: a held lair waits for a sweep again
int[] Function SweepTargets(Location akLair, Faction akFaction = None) global native  ; form ids: hostile now, of akFaction, or turrets
int Function ParseFormId(string asText) global native  ; "0016997F" / "0x0016997F" / "#1481087" -> id, 0 if unreadable
float Function GroundAt(float afX, float afY, float afZ) global native  ; real ground there from just above z (ground.json), -1000000 if unknown
int[] Function PostGroundFoes(float afX, float afY, float afRadius, string asOwner) global native  ; others hostile on a post's ground ("" ours)
bool Function PostOverrunInGame(string asNode) global native  ; its soldiers killed by others, none by us: a wreck
int[] Function InsideBattleHere() global native  ; the player inside an assault's place: [battle, game's people inside, Location id], [] if not
float[] Function EnterInside(int aiBattle, int aiGameHeads, int aiExtrasAlive) global native  ; [ok, share found dead, extras, heads alive, squad size]
int Function InsideReport(int aiBattle, int aiKills, float afOursLost, bool abCellEmpty) global native  ; 0 gone, 1 goes on, 2 the place is ours
bool Function LeaveInside(int aiBattle) global native  ; the player came out: the hourly rounds go on
; Sectors with no lair node: which wait for a sweep, their area and faction, the
; generic enemies of a faction around a centre, and closing the sweep.
int[] Function SweepZones() global native
float[] Function ZoneArea(int aiZone) global native  ; [x, y, radius]
string Function ZoneFaction(int aiZone) global native
int[] Function SweepTargetsNear(float afX, float afY, float afRadius, Faction akFaction) global native  ; form ids
int[] Function SweepTargetsZone(float afX, float afY, float afRadius, Location akLair, Faction akFaction) global native  ; single-pass area + location union
bool Function HasHostilesNear(ObjectReference akCenter, float afRadius) global native
bool Function ZoneSwept(int aiZone) global native
int Function AlliesNear(Faction akFaction, ObjectReference akCenter, float afRadius) global native  ; living, not hostile, loaded
bool Function LocationWithin(Location akLoc, Location akParent) global native  ; akLoc is akParent or inside it
Function NoteMod(string asPlugin) global native  ; logs a detected compatibility mod

; ---------------------------------------------------------------- events
; Event types (match dplc::EventType):
;  0 departed, 1 ambush (SOS), 2 repelled, 3 raided,
;  4 delivered, 5 cancelled, 6 loot expired, 7..11 sectors, 12..15 battles,
;  16 settlement attacked, 17 held, 18 occupied, 19 liberated, 20 uprising (a battle
;  starts; won = 19), 21 uprising crushed, 22 artillery fired (EventBattleNumbers[0] =
;  shells left)

int Function EventCount() global native
; Removes the first aiCount events (the ones you just handled).
Function ClearEvents(int aiCount) global native
int Function EventType(int i) global native
int Function EventCaravan(int i) global native
float[] Function EventPosition(int i) global native   ; [x, y, z]
string Function EventNodeId(int i) global native
string Function EventFaction(int i) global native
string Function EventMessage(int i) global native
int[] Function EventItemIDs(int i) global native  ; form ids (Controller.FormsOf)
int[] Function EventCounts(int i) global native

; ---------------------------------------------------------------- nodes & loot
Form Function NodeForm(string asNode) global native
; The node's "form" split for Game.GetFormFromFile (prefer these over NodeForm).
string Function NodeFormFile(string asNode) global native
int Function NodeFormID(string asNode) global native
string Function NearestNodeId(float afX, float afY, float afMaxDistance) global native
; Convoy crates: the settlement a crate stands in.
string Function NearestSettlementId(float afX, float afY, float afMaxDistance) global native
; Settlements a crate in asOrigin can send to (all others, roads.json order).
int Function DestinationCount(string asOrigin) global native
string Function DestinationAt(string asOrigin, int aiIndex) global native
; A settlement's Location (its name on menus), split for Game.GetFormFromFile.
string Function NodeLocationFile(string asNode) global native
int Function NodeLocationID(string asNode) global native
string Function NodeName(string asNode) global native
float[] Function NodePosition(string asNode) global native  ; [x, y, z], empty if unknown
bool Function SetAliasText(Quest akQuest, int aiAliasID, Form akForm) global native  ; name <Alias=...> prints; None clears
string Function LairWithLootNear(float afX, float afY, float afRadius) global native
; Cargo creatures left on the road (they carry nothing off): where, then take it.
float[] Function RoadLootNear(float afX, float afY, float afRadius) global native
int[] Function TakeRoadLootIDs(float afX, float afY, float afRadius) global native  ; form ids; counts: LastLootCounts
int[] Function TakeLootItemIDs(string asLair) global native  ; form ids
int[] Function LastLootCounts() global native

; ---------------------------------------------------------------- terminal
string Function ThreatReport() global native
string Function ConvoyReport() global native
string Function StatsReport() global native
string Function ChokepointReport() global native

; ---------------------------------------------------------------- v25 biome / disguise / food / artillery / nerve / spy
string[] Function PreviewRoadsideSite(float afX, float afY) global native
bool Function RollbackRoadside(string asNode) global native
string Function SiteBiome(string asId) global native
int[] Function SitePieceForms(string asId) global native
int[] Function SetPieceFormsFor(string asBiome, int aiTier, bool abBuilding) global native
float[] Function SetPieceOffsetsFor(string asBiome, int aiTier, bool abBuilding) global native
int[] Function PlanCheckpointSetForms(string asNode, int aiTier, bool abBuilding) global native
; A held sector's camp laid out on the spot: [1 ok / 0 no ground, core x, y, z, facing,
; pieces, watch posts]; then each piece [role, x, y, z, heading, angle X, angle Y] (roles:
; 0 flag, 1 fire, 2 tent, 3 bed, 4 crate, 5 watch, 6 barrier, 7 work), forms in piece order,
; each watch post [x, y, z, heading].
; A post we took empty: [1 empty / 0 not, hours until they come back for it, men on the way,
; hours until they arrive (0 none sent), men it needs]; empty when it is not ours.
float[] Function PostClaim(string asNode) global native
string Function PostLostTo(string asNode) global native
float Function SendMenToPost(string asNode) global native  ; hours; -1 not empty / sent, -2 no men
float[] Function PlanHeldCamp(int aiZone, float afX, float afY, float afZ, int aiMaxMen) global native
float[] Function PlanCampPreview(int aiZone, float afX, float afY, float afZ, int aiMen) global native  ; as PlanHeldCamp, a camp of aiMen whoever holds it
float[] Function PlanRearCamp(string asNode, bool abEnemy) global native  ; as PlanHeldCamp
float[] Function HeldCampPiece(int aiIndex) global native
int[] Function HeldCampForms() global native
float[] Function HeldCampWatch(int aiIndex) global native
int[] Function SiteClutterRefs(float afX, float afY, float afRadius, bool abWantDisable, bool abInterior) global native
int[] Function SiteClutterToPutBack(float afX, float afY, float afRadius, bool abInterior) global native  ; super mutant roof patches an older sweep took away (disabled): enable them
int Function InteriorSectorState() global native  ; 1 player-held interior, -1 enemy-held interior, 0 other
Function RevealSite(string asId) global native
Function RevealDisguisedSite(string asId) global native
string Function LairWithLootInLocation(Location akLoc) global native
bool Function IsSupplyFood(Form akForm) global native
int[] Function FilterSupplyFoods(Form[] akForms) global native
int[] Function ScanSupplyFoods(ObjectReference akBench, float afKeep, int aiScanMax, int aiKindsMax) global native
int[] Function LastSupplyCounts() global native
Function PlaceRefTransform(ObjectReference akRef, float afX, float afY, float afZ, float afAngleX, float afAngleY, float afAngleZ) global native
bool Function PlaceInteriorGuard(Actor akGuard, Actor akPlayer, float afDX, float afDY, float afDZ, float afHeading) global native
Function SetArtilleryBatteries(string[] asNodes) global native
Function SetSettlementArtillery(string asNode, bool abHasGuns) global native
bool Function DonateCastleShell(int aiCount) global native
int Function TotalArtilleryShells() global native
int Function ArsenalShells() global native
bool Function EnemyCastleCovers(float afX, float afY) global native
float Function MaxOrderSynths() global native
float Function SynthTeleportCooldown() global native
Function RecordCaptiveKilled(string asFaction, int aiCount) global native
Function RecordNerveRoute(string asFaction) global native
float Function Mercy() global native
float Function FearOf(string asFaction) global native
string[] Function SpyTargets() global native

; ---------------------------------------------------------------- AE 1.11.240 3D / tactical / environment systems
float[] Function BattleSpotsEx() global native  ; [x, y, kind, factionCode] (1 gunners, 2 raiders/forged, 3 bos, 4 institute, 5 supermutants, 6 other)
float[] Function BattleVolleyVector(float afBx, float afBy, float afBz, float afSpread, float afMinElev, float afMaxElev) global native  ; [ox, oy, oz, pitchDeg, 0, yawDeg, tx, ty, tz]
float[] Function FlareAimVector(float afX, float afY, float afZ) global native  ; [ox, oy, oz, pitchDeg, 0, yawDeg]
float[] Function ArtillerySkyArc(int aiBattle, float afTx, float afTy, float afTz) global native  ; [ox, oy, oz, pitchDeg, 0, yawDeg, batDist]
int[] Function SoldiersForContext(int aiZone, string asNode, int aiBattle, int aiMax) global native  ; never one already standing somewhere
Function RefreshSoldierNames() global native  ; the names over placed soldiers' heads follow their rank, their clothes stay their own (one call a tick)
bool Function NameCrewMan(Actor akActor, int aiJob) global native  ; a crewman's own name: 0 carpenter, 1 labourer, 2 foreman
int[] Function SoldierAppearanceRows(int[] aiSoldiers, bool abKeepClothes) global native  ; [sex, face FormID] per name
string Function DescribeBody(Actor akActor) global native  ; who he is and the NPC his face is drawn from
; Names him (and logs who he is); with WATM he wears his own clothes. akStandIn: the man this body
; takes the place of: it turns and is linked as he was.
bool Function ApplySoldierIdentity(Actor akActor, int aiSoldierId, Actor akStandIn = None) global native
bool Function ApplySoldierName(Actor akActor, int aiSoldierId) global native  ; as ApplySoldierIdentity, but he keeps what he wears (the work crew)
Function UnregisterSoldier3D(Actor akActor) global native
float[] Function SyncEnvironment() global native  ; [weatherCode 0..4, radioFreedomOn 0/1, lightsWanted 0/1, gameHour]
bool Function IsCampLightForm(int aiFormId) global native
int Function PrepareFlagSwaps(float afX, float afY, float afRadius, bool abInterior, int[] aiPlacedKeys) global native  ; only rows with something to do: held and not up, or up and not held
int[] Function FlagRefStates(ObjectReference[] akRefs, float afX, float afY, float afRadius, bool abInterior) global native  ; per ref: -1 gone, 0 out of reach (far / other cell), 1 up, 2 up with 3D
int[] Function FlagRestoreStates(ObjectReference[] akOriginals, ObjectReference[] akCleans, bool[] abSwaps) global native
int[] Function SpawnFlagRefs(int[] aiRows) global native  ; disabled clean flags for those rows (not swaps): FormID or 0 each
bool Function HasEnableParent(ObjectReference akRef) global native
int[] Function FlagPassRows(float afX, float afY, float afRadius, bool abInterior, int[] aiPlacedKeys, int aiMaxAdd, int aiMaxUp, int aiMaxDrop) global native  ; rows to act on now, 6 ints each: [entryKey, origRefId, cleanFormId, isSwap, heldByUs, dress]; drops first, then adds nearest first
int[] Function SpawnFlagRows(int[] aiRows) global native  ; what those FlagPassRows rows put up (covers and swaps' stand-ins), placed, turned, scaled; disabled only when to be dressed: FormID or 0 each
bool Function CleanSwapIsSetUp() global native  ; the clean swap's remap list already set this game run
Function MarkCleanSwapSetUp() global native
int[] Function FlagSwapIds(int aiIndex) global native  ; [entryKey, origRefId, cleanFormId, isSwap 0/1, heldByUs 0/1, dress 0/1, cover 0/1]
float[] Function FlagSwapTransform(int aiIndex) global native  ; [x, y, z, rxDeg, ryDeg, rzDeg, scale]
string Function PlaceReport(string asSite) global native  ; the war's view of one place and why (also in DPLC.log)
int Function CleanFlagSwapId() global native  ; DPLC.esp local FormID of the clean flag material swap (0: none)
int Function CrewBaseId(int aiJob) global native  ; DPLC.esp local FormID of the crew NPC for a job: 0 carpenter, 1 labourer, 2 foreman (0: none)
float[] Function TacticalCoverSpots(float afX, float afY, float afZ, float afEnemyHeading, int aiCount, float afRadius) global native  ; [x, y, z, ...]
float[] Function RoadNavWaypoints(float afFromX, float afFromY, float afToX, float afToY, int aiMaxPoints) global native  ; [x, y, z, ...]
float[] Function InteriorCampAnchorHere() global native  ; [x, y, z, heading, clearRadius]
int Function RestoreRemapCount() global native  ; restore.json's cleaned materials
string Function RestoreRemapSource(int aiIndex) global native  ; the game's material (under Materials\)
string Function RestoreRemapTarget(int aiIndex) global native  ; our cleaned one
float[] Function InteriorBedsHere() global native  ; [x, y, z, heading] per bed of a held place in this cell

; ---------------------------------------------------------------- AE 1.11.240 Tier S: batch spawn, native workshops, agent FF & event sinks
int[] Function SpawnHeldCampBatch(bool abLightsOn) global native
int[] Function SpawnCheckpointBatch(bool abLightsOn) global native
int[] Function SpawnRefsBatch(int[] aiForms, float[] afTransforms, bool abLightsOn) global native
; Fallout4.esm forms set on the real ground below each [x, y, z, heading] (at most 40) in one
; call, shown at once; 0 for a piece left out (unknown form, ground under water).
int[] Function SpawnGroundedBatch(int[] aiForms, float[] afXYZH) global native
int[] Function SpawnCrewBatch(int[] aiForms, float[] afXYZH, bool[] abWorkSpots) global native  ; a piece needs live floor support
; One actor of akBase per [x, y, z, heading] (at most 30) in one call; with abOnGround z goes to
; the real ground where it is known. [FormID or 0, 1 if on known ground] per actor; empty when
; balance.json nativeActorSpawn is off (place them one by one then).
int[] Function SpawnActorsBatch(Form akBase, float[] afXYZH, bool abOnGround) global native
int Function SyncWorkshopsNative(bool abGunsUnlocked) global native  ; owned settlement count, or -1 if unavailable
Function RegisterAgent3D(Actor akAgent, string asName, string asZone) global native
Function UnregisterAgent3D(Actor akAgent) global native
int Function PollInstantNightRaid() global native  ; battle id sprung by player shot, 0 none

; Live physics raycast, positional audio, Institute relay FX, linked ref, rooftops, visual camp wires (Tier A/B)
float Function RaycastGround(float afX, float afY, float afZ, float afUp = 200.0, float afDown = 400.0) global native
bool Function HasLineOfSight3D(float afX1, float afY1, float afZ1, float afX2, float afY2, float afZ2) global native
bool Function PlaySound3DAt(int aiSoundFormId, float afX, float afY, float afZ, int aiDelayMs = 0, int aiAttenuation = 0) global native
bool Function PlayDelayedArtilleryBoom(float afX, float afY, float afZ, float afOriginDist) global native
bool Function PlayRadioCueChain(bool abUrgent = false) global native
bool Function PlayRelayTeleportFX(Actor akActor, float afDuration = 2.0) global native
bool Function SetLinkedRefNative(ObjectReference akRef, ObjectReference akTarget) global native
float[] Function NavmeshSpots(float[] afXYZH) global native  ; per spot [x, y, z, 1 on the loaded navmesh / 0 none near]
int[] Function HeldManMarkers(ObjectReference akAnchor, float[] afNav, int aiLimit) global native
int[] Function FightersState(Actor[] akWho, Actor[] akAgainst) global native  ; per man: 0 gone/dead, else 1 +2 aggression < 1 +4 confidence < 1 +8 foe (akAgainst[i % n]) alive
int[] Function GroupSexes(Actor[] akGroup) global native  ; per one: 0 man, 1 woman, -1 none or dead
int[] Function CrewSnapStates(Actor[] akMen, ObjectReference[] akSpots) global native  ; 0 gone/dead, 1 nearby, 2 needs 3D, 3 at work, 4 needs to walk
int Function SetPackageSpeed(Package akPackage, int aiSpeed) global native  ; in memory, each game load: 0 walk, 1 jog, 2 run, 3 fast walk; returns the old speed, -1 none
int[] Function LinkGroupTo(Actor[] akGroup, ObjectReference akTarget, bool abLinkFighters) global native  ; per man: 0 gone/dead, 1 linked, 2 fighting (linked only with abLinkFighters, else unlinked)
float[] Function RooftopWatchSpots(float afX, float afY, float afZ, float afEnemyHeading, int aiCount, float afRadius) global native
int Function SpawnPowerWire(float afX1, float afY1, float afZ1, float afX2, float afY2, float afZ2, float afSlack = 24.0) global native
int[] Function StringCampWires(ObjectReference[] akRefs) global native  ; a camp's wires in one call: their FormIDs

; ---- tick cost cuts
bool Function AnyClearedSiteNear(float afX, float afY) global native  ; LookAtClearedSites has something to look at from here (no frame wait)
; A small memory for scripts, cleared on every load: MemoDue is true when afSeconds of real
; time have passed since it last said true for asKey (or never), and stamps it.
bool Function MemoDue(string asKey, float afSeconds) global native
int Function MemoInt(string asKey, int aiDefault) global native
Function SetMemoInt(string asKey, int aiValue) global native
bool Function NotifyQueued(string asText) global native  ; a HUD notification shown next frame, no frame wait; false: use Debug.Notification

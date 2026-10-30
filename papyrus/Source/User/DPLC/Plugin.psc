Scriptname DPLC:Plugin Native Hidden
{Native functions provided by DPLC.dll (F4SE). Global only; never attach this script.}

; ---------------------------------------------------------------- lifecycle
bool Function Initialize() global native
bool Function ReloadData() global native
; Pass Utility.GetCurrentGameTime(). The plugin advances by the difference.
Function Advance(float afGameDaysPassed) global native

; ---------------------------------------------------------------- commands
; aiCarrier: 0 = Brahmin, 1 = Robot.
; Returns the convoy id (> 0) or a negative error:
;  -1 unknown node, -2 same node, -3 no route, -4 over capacity,
;  -5 no carriers, -6 empty cargo, -100 plugin data not loaded
int Function Dispatch(string asLabel, string asOrigin, string asDestination, int aiCarrier, int aiCarrierCount, float afEscortPower, Form[] akItems, int[] aiCounts) global native
bool Function CancelConvoy(int aiConvoy) global native
bool Function PlayerEngaged(int aiConvoy) global native
bool Function ResolveByPlayer(int aiConvoy, bool abWon, float afCargoSurvival) global native
; Fresh SOS: the player's distance to it (-1 if unknown) and the timescale. The caravan
; then holds for the player's run time x margin x escort strength. Returns the hold
; in game hours, or -1.
float Function SetSOSDistance(int aiConvoy, float afDistance, float afTimeScale) global native

int Function AddCheckpoint(string asNode, float afStrength) global native
bool Function RemoveCheckpoint(int aiCheckpoint) global native
bool Function SetZoneModifier(string asZone, float afModifier) global native
bool Function LairCleared(string asLair) global native  ; true only the first time per respawn
int Function LairCount() global native
string Function LairAt(int aiIndex) global native
Function NoteMod(string asPlugin) global native  ; logs a detected compatibility mod

; ---------------------------------------------------------------- events
; Event types (match dplc::EventType):
;  0 departed, 1 ambush (SOS), 2 repelled, 3 raided,
;  4 delivered, 5 cancelled, 6 loot expired

int Function EventCount() global native
; Removes the first aiCount events (the ones you just handled).
Function ClearEvents(int aiCount) global native
int Function EventType(int i) global native
int Function EventCaravan(int i) global native
float[] Function EventPosition(int i) global native   ; [x, y, z]
string Function EventNodeId(int i) global native
string Function EventFaction(int i) global native
string Function EventMessage(int i) global native
Form[] Function EventItems(int i) global native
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
bool Function SetAliasText(Quest akQuest, int aiAliasID, Form akForm) global native  ; name <Alias=...> prints; None clears
string Function LairWithLootNear(float afX, float afY, float afRadius) global native
Form[] Function TakeLootItems(string asLair) global native
int[] Function LastLootCounts() global native

; ---------------------------------------------------------------- terminal
string Function ThreatReport() global native
string Function ConvoyReport() global native
string Function StatsReport() global native
string Function ChokepointReport() global native

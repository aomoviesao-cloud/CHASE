Scriptname DPLC:OtherWar Native Hidden
{Native functions about another mod's war beside ours (DPLC.dll, other_war.cpp). Global only.}

bool Function HasWord(string asList, string asWord) global native  ; asWord in "|one|two|"
int Function GuestCount() global native                 ; places another mod's people may settle in
int[] Function GuestMarkers(int aiBase) global native   ; their enable markers (IDs in GuestPlugin)
string Function GuestPlugin(int aiBase) global native
Function SetGuest(int aiBase, bool abThere) global native
Function SetLand(int[] aiLocations) global native       ; Locations the player holds in that war
Function SetFights(int[] aiLocations, bool abRaids) global native  ; where it fights now; its raids run

Function SetCampDefenses(float[] afCenters, bool abUnresolved) global native
string Function OverrunCamp(float afX, float afY, float afRadius) global native
int Function CampGuards(string asId) global native
bool Function RetakeCamp(string asId) global native

Scriptname DPLC:SS2Link Hidden
{Reads Sim Settlements 2's war, so the two mods fight one war. Works without it: its scripts are
 only asked by name (CastAs, GetPropertyValue), nothing here needs them to compile or to load.
 It only reads; nothing of Sim Settlements 2 is changed.}

int Function EVERY_TICKS() global
    return 4  ; one look each 20 s (5 s ticks), the three looks in turn: each once a minute
EndFunction

Function Check(DPLC:Controller ctl) global
    ctl.PSS2Ticks -= 1
    if ctl.PSS2Ticks > 0
        return
    endif
    ctl.PSS2Ticks = EVERY_TICKS()
    if !Game.IsPluginInstalled("SS2.esm")
        DPLC:OtherWar.SetLand(new int[0])  ; not there, or taken out of the game: nothing is held there any more
        DPLC:OtherWar.SetFights(new int[0], false)
        ctl.PSS2Ticks = 60
        return
    endif
    int look = ctl.PSS2Look
    ctl.PSS2Look = (look + 1) % 3
    if look == 0
        LookAtLand()
    elseif look == 1
        LookAtFights()
    else
        LookAtGuests()
    endif
EndFunction

; The script of one of its quests, None while the quest does not run yet.
ScriptObject Function Manager(int aiQuest, string asScript) global
    Quest q = Game.GetFormFromFile(aiQuest, "SS2.esm") as Quest
    if !q || !q.IsRunning()
        return None
    endif
    return q.CastAs(asScript)
EndFunction

; The Locations in an array property, their form IDs added to akInto.
Function AddLocations(ScriptObject akFrom, string asProperty, int[] aiInto) global
    Var held = akFrom.GetPropertyValue(asProperty)
    if !held
        return
    endif
    Var[] all = Utility.VarToVarArray(held)
    int i = 0
    while i < all.Length && aiInto.Length < 127
        Location loc = all[i] as Location
        if loc
            aiInto.Add(loc.GetFormID())
        endif
        i += 1
    endwhile
EndFunction

Function LookAtLand() global
    ScriptObject empires = Manager(0x0000EAF8, "SimSettlementsV2:quests:EmpireManager")
    if !empires
        return  ; not known now: what was told before stays
    endif
    ObjectReference data = empires.GetPropertyValue("PlayerEmpireData") as ObjectReference
    if !data
        return
    endif
    ScriptObject empire = data.CastAs("SimSettlementsV2:ObjectReferences:EmpireData")
    if !empire
        return
    endif
    int[] land = new int[0]
    AddLocations(empire, "ControlledLocations_Other", land)
    AddLocations(empire, "ControlledLocations_Settlements", land)
    DPLC:OtherWar.SetLand(land)
EndFunction

Function LookAtFights() global
    ScriptObject invasions = Manager(0x0004BADB, "SimSettlementsV2:quests:InvasionManager")
    int[] fights = new int[0]
    bool raids = false
    if invasions
        raids = invasions.GetPropertyValue("bRaidLoopStarted") as bool
        Var held = invasions.GetPropertyValue("UnderAttackTargetLocationAliases")
        if held
            Var[] all = Utility.VarToVarArray(held)
            int i = 0
            while i < all.Length
                LocationAlias at = all[i] as LocationAlias
                if at && at.GetLocation()
                    fights.Add(at.GetLocation().GetFormID())
                endif
                i += 1
            endwhile
        endif
    endif
    DPLC:OtherWar.SetFights(fights, raids)
EndFunction

Function LookAtGuests() global
    int n = DPLC:OtherWar.GuestCount()
    int base = 0
    while base < n
        string plugin = DPLC:OtherWar.GuestPlugin(base)
        bool there = false
        if Game.IsPluginInstalled(plugin)
            int[] markers = DPLC:OtherWar.GuestMarkers(base)
            int i = 0
            while i < markers.Length && !there
                ObjectReference marker = Game.GetFormFromFile(markers[i], plugin) as ObjectReference
                there = marker && marker.IsEnabled()
                i += 1
            endwhile
        endif
        DPLC:OtherWar.SetGuest(base, there)
        base += 1
    endwhile
EndFunction

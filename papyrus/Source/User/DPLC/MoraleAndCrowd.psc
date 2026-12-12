Scriptname DPLC:MoraleAndCrowd Hidden
{Modular helper extracted from DPLC:Controller.}

RefCollectionAlias Function FleeCrowd(DPLC:Controller ctl) global
    if !ctl.PCrowdCache
        ctl.PCrowdCache = ctl.GetAlias(ctl.FLEEING_ALIAS) as RefCollectionAlias
    endif
    return ctl.PCrowdCache
EndFunction

; The marching column's collection (CK part Y: DPLC_March, a walk to the linked reference with
; weapons in hand); None until the quest has it.
RefCollectionAlias Function MarchCrowd(DPLC:Controller ctl) global
    if !ctl.PMarchCrowdCache
        ctl.PMarchCrowdCache = ctl.GetAlias(ctl.MARCH_ALIAS) as RefCollectionAlias
    endif
    return ctl.PMarchCrowdCache
EndFunction

bool Function RunOff(DPLC:Controller ctl, Actor akWho, ObjectReference akGoal, float afSpeed = 135.0, bool abCowed = false) global
    if !akWho || !akGoal || !FleeCrowd(ctl)
        return false
    endif
    if !ctl.PRunners
        ctl.PRunners = new Actor[0]
        ctl.PRunnerGoals = new ObjectReference[0]
    endif
    int i = ctl.PRunners.Find(akWho)
    if i >= 0 && ctl.PRunnerGoals[i] == akGoal
        return true  ; on its way already
    endif
    if i >= 0
        ctl.PRunnerGoals[i] = akGoal
    elseif ctl.PRunners.Length < 120
        ctl.PRunners.Add(akWho)
        ctl.PRunnerGoals.Add(akGoal)
    endif
    Var[] args = new Var[4]
    args[0] = akWho
    args[1] = akGoal
    args[2] = afSpeed
    args[3] = abCowed
    ctl.CallFunctionNoWait("RunOffNow", args)
    return true
EndFunction

Function RunOffNow(DPLC:Controller ctl, Actor akWho, ObjectReference akGoal, float afSpeed, bool abCowed) global
    if !akWho || akWho.IsDead()
        return
    endif
    if abCowed
        akWho.SetValue(Game.GetAggressionAV(), 0.0)
        akWho.SetValue(Game.GetConfidenceAV(), 0.0)
    endif
    akWho.SetValue(SpeedMultAV(ctl), afSpeed)
    akWho.SetLinkedRef(akGoal)
    RefCollectionAlias crowd = FleeCrowd(ctl)
    if crowd.Find(akWho) < 0
        crowd.AddRef(akWho)
    endif
    akWho.StopCombat()
    akWho.EvaluatePackage()
EndFunction

Function StopRunning(DPLC:Controller ctl, Actor akWho) global
    if !akWho || !ctl.PRunners
        return
    endif
    int i = ctl.PRunners.Find(akWho)
    if i < 0
        return
    endif
    ctl.PRunners.Remove(i)
    ctl.PRunnerGoals.Remove(i)
    Var[] args = new Var[1]
    args[0] = akWho
    ctl.CallFunctionNoWait("StopRunningNow", args)
EndFunction

Function StopRunningNow(DPLC:Controller ctl, Actor akWho) global
    if !akWho
        return
    endif
    RefCollectionAlias crowd = FleeCrowd(ctl)
    if crowd && crowd.Find(akWho) >= 0
        crowd.RemoveRef(akWho)
    endif
    if !akWho.IsDead()
        akWho.SetLinkedRef(None)
        akWho.SetValue(SpeedMultAV(ctl), 100.0)
        akWho.EvaluatePackage()
    endif
EndFunction

Function TidyFleeCrowd(DPLC:Controller ctl) global
    if ctl.PRunners
        int k = ctl.PRunners.Length
        while k > 0
            k -= 1
            if !ctl.PRunners[k]
                ctl.PRunners.Remove(k)
                ctl.PRunnerGoals.Remove(k)
            endif
        endwhile
    endif
    ctl.PTidyTicks += 1
    if ctl.PTidyTicks >= 6 && FleeCrowd(ctl)
        ctl.PTidyTicks = 0
        ctl.CallFunctionNoWait("TidyFleeCrowdNow", new Var[0])
    endif
EndFunction

Function TidyFleeCrowdNow(DPLC:Controller ctl) global
    RefCollectionAlias crowd = FleeCrowd(ctl)
    int k = crowd.GetCount()
    while k > 0
        k -= 1
        Actor a = crowd.GetAt(k) as Actor
        if !a || a.IsDead() || a.IsDisabled()
            crowd.RemoveRef(crowd.GetAt(k))
            if a && ctl.PRunners
                int i = ctl.PRunners.Find(a)
                if i >= 0
                    ctl.PRunners.Remove(i)
                    ctl.PRunnerGoals.Remove(i)
                endif
            endif
        endif
    endwhile
EndFunction

ActorValue Function SpeedMultAV(DPLC:Controller ctl) global
    if !ctl.PSpeedMultCache
        ctl.PSpeedMultCache = Game.GetFormFromFile(0x000002DA, "Fallout4.esm") as ActorValue  ; SpeedMult
    endif
    return ctl.PSpeedMultCache
EndFunction

bool Function FactionBreaks(DPLC:Controller ctl, string asFaction) global
    return asFaction == "gunners" || asFaction == "raiders" || asFaction == "forged"
EndFunction

int Function AliveIn(DPLC:Controller ctl, Actor[] akGroup) global  ; alive and not taken off, one DLL call
    if !akGroup || akGroup.Length == 0
        return 0
    endif
    return DPLC:Plugin.GroupAlive(akGroup)
EndFunction

bool Function TakesCaptives(DPLC:Controller ctl, string asFaction) global
    return asFaction == "gunners" || asFaction == "raiders" || asFaction == "forged" || asFaction == "triggermen"
EndFunction

bool Function CanSurrender(DPLC:Controller ctl, Actor akWho, string asFaction) global
    if !akWho || akWho.IsDead()
        return false
    endif
    if asFaction == "gunners"
        return DPLC:Plugin.Mercy() >= 0.7 && akWho.GetValuePercentage(Game.GetHealthAV()) < 0.4 && akWho.GetValue(Game.GetConfidenceAV()) <= 1.0 && ctl.PBattle3DPlan == ctl.PLAN_ENCIRCLE
    elseif asFaction == "forged"
        return akWho.GetValuePercentage(Game.GetHealthAV()) < 0.4 && akWho.GetValue(Game.GetConfidenceAV()) <= 0.0
    elseif asFaction == "raiders" || asFaction == "triggermen"
        return true
    elseif asFaction == "institute"
        return IsInstituteScientist(akWho)
    endif
    return false  ; super mutants, synths, creatures, machines: to the death
EndFunction

; The Institute's scientists are people: human, not synths, not coursers (those are brave or
; foolhardy; the game's scientists are average at most).
bool Function IsInstituteScientist(Actor akWho) global
    Race human = Game.GetFormFromFile(0x00013746, "Fallout4.esm") as Race  ; HumanRace
    Faction synths = Game.GetFormFromFile(0x00083B31, "Fallout4.esm") as Faction  ; SynthFaction
    if !human || akWho.GetRace() != human || (synths && akWho.IsInFaction(synths))
        return false
    endif
    return akWho.GetValue(Game.GetConfidenceAV()) <= 2.0
EndFunction

; The body a sector's captives are shown with: their own people's ("" none).
ActorBase Function CaptiveBase(DPLC:Controller ctl, string asFaction) global
    if asFaction == ""
        return None
    elseif asFaction == "institute"
        int scientist = 0x000C9AC3  ; InstituteScientistMale
        if Utility.RandomInt(0, 1) == 1
            scientist = 0x000C9AC5  ; InstituteScientistFemale
        endif
        return Game.GetFormFromFile(scientist, "Fallout4.esm") as ActorBase
    endif
    return EnemyBase(ctl, asFaction)
EndFunction

; Men at a post, a held sector or a camp, ours or theirs, live there (2026-11-21): in the
; PostGuards collection (CK part T) their package lets them sit, cook, smoke and stand
; guard at the furniture round them; a fight breaks it at once. Without the CK part:
; nothing (they stand as before). akHome (on): the place they live round, their linked
; ref (CK part U: the packages work round it; part T alone: round where they were set).
; Off: out of the watch too (DPLC:Watch), before a man is deleted or leaves the place.
Function Sandbox(DPLC:Controller ctl, Actor akWho, bool abOn, ObjectReference akHome = None) global
    if !akWho
        return
    endif
    if !abOn
        DPLC:Watch.Forget(ctl, akWho)
        SandboxOut(ctl, akWho)
        return
    endif
    ; who is in it, kept here: taking out one never put in costs nothing (most men are
    ; deleted by code paths that do not know)
    Actor[] inIt = ctl.PSandboxed
    if inIt && inIt.Find(akWho) >= 0
        return
    endif
    RefCollectionAlias crowd = ctl.GetAlias(ctl.POST_GUARDS_ALIAS) as RefCollectionAlias
    if !crowd
        return
    endif
    if !inIt
        inIt = new Actor[0]
        ctl.PSandboxed = inIt
    endif
    if inIt.Length < 120
        if akHome
            akWho.SetLinkedRef(akHome)
        endif
        crowd.AddRef(akWho)
        inIt.Add(akWho)
        akWho.EvaluatePackage()
    endif
EndFunction

; A whole group into PostGuards round akHome: their links set in one DLL call, the collection
; read once (2026-12-06: four calls a man, a camp's ten men some 600 ms as HeldSettle).
Function SandboxGroup(DPLC:Controller ctl, Actor[] akMen, ObjectReference akHome) global
    if akMen.Length == 0
        return
    endif
    RefCollectionAlias crowd = ctl.GetAlias(ctl.POST_GUARDS_ALIAS) as RefCollectionAlias
    if !crowd
        return
    endif
    Actor[] inIt = ctl.PSandboxed
    if !inIt
        inIt = new Actor[0]
        ctl.PSandboxed = inIt
    endif
    Actor[] fresh = new Actor[0]
    int i = 0
    while i < akMen.Length
        if akMen[i] && inIt.Find(akMen[i]) < 0 && inIt.Length + fresh.Length < 120
            fresh.Add(akMen[i])
        endif
        i += 1
    endwhile
    if fresh.Length == 0
        return
    endif
    int[] st = DPLC:Plugin.LinkGroupTo(fresh, akHome, true)
    i = 0
    while i < fresh.Length
        if i < st.Length && st[i] != 0
            crowd.AddRef(fresh[i])
            inIt.Add(fresh[i])
            fresh[i].EvaluatePackage()
        endif
        i += 1
    endwhile
EndFunction

; Out of PostGuards only (DPLC:Watch puts him on watch).
Function SandboxOut(DPLC:Controller ctl, Actor akWho) global
    Actor[] inIt = ctl.PSandboxed
    if !inIt || !akWho
        return
    endif
    int at = inIt.Find(akWho)
    if at < 0
        return
    endif
    RefCollectionAlias crowd = ctl.GetAlias(ctl.POST_GUARDS_ALIAS) as RefCollectionAlias
    if crowd
        crowd.RemoveRef(akWho)
    endif
    inIt.Remove(at)
EndFunction

; Giving up looks like it (2026-11-21): hands up at once (the game's cower, as when the
; player intimidates someone), then down on the knees, hands tied, a few seconds later.
; Only those built like people (humans, ghouls who are not feral); others just stop.
Function HandsUp(DPLC:Controller ctl, Actor akWho) global
    if !akWho || akWho.IsDead()
        return
    endif
    Race r = akWho.GetRace()
    bool person = r == Game.GetFormFromFile(0x00013746, "Fallout4.esm") as Race || r == Game.GetFormFromFile(0x000EAFB6, "Fallout4.esm") as Race  ; HumanRace, GhoulRace
    if !person
        return
    endif
    ; The game refuses an idle in a fighting stance, staggered or before the body is loaded
    ; (seen 2026-11-28: some gave up and just stood): out of the fight first, and when the
    ; hands still do not go up, straight down on the knees, bound, so every one who gave up
    ; shows it.
    akWho.StopCombat()
    akWho.StopCombatAlarm()
    akWho.EvaluatePackage()
    bool up = false
    Idle cower = Game.GetFormFromFile(0x0022C668, "Fallout4.esm") as Idle  ; cowerStart
    if cower && akWho.Is3DLoaded()
        up = akWho.PlayIdle(cower)
    endif
    float now = Utility.GetCurrentRealTime()
    if !up
        DPLC:Plugin.NoteDiagnostic("Hands up refused: " + akWho.GetFormID() + " (in combat " + akWho.IsInCombat() + ", 3D " + akWho.Is3DLoaded() + "): kneels bound")
        if akWho.Is3DLoaded()
            akWho.SetRestrained(true)
            return
        endif
        now -= ctl.CAPTIVE_HANDS_UP  ; not loaded yet: bound as soon as it is (RestrainLater)
    endif
    ; Lengths only: an empty array equals None and reads false (2026-11-28)
    Actor[] who = ctl.PRestrainWho
    float[] at = ctl.PRestrainAt
    if who.Length == 0 || who.Length != at.Length
        who = new Actor[0]
        at = new float[0]
        ctl.PRestrainWho = who
        ctl.PRestrainAt = at
    endif
    if who.Find(akWho) < 0 && who.Length < 64
        who.Add(akWho)
        at.Add(now)
    endif
EndFunction

; Every tick: those who put their hands up a while ago kneel, hands tied. One whose body is not
; loaded yet waits (a minute at most): bound out of sight, the game drops it.
Function RestrainLater(DPLC:Controller ctl) global
    Actor[] who = ctl.PRestrainWho
    if who.Length == 0
        return
    endif
    float[] at = ctl.PRestrainAt
    float now = Utility.GetCurrentRealTime()
    float wait = ctl.CAPTIVE_HANDS_UP
    int k = who.Length - 1
    while k >= 0
        if k >= at.Length || now - at[k] >= wait || now < at[k]
            bool keep = false
            if who[k] && !who[k].IsDead()
                if who[k].Is3DLoaded()
                    who[k].StopCombat()
                    who[k].SetRestrained(true)
                else
                    keep = k < at.Length && now >= at[k] && now - at[k] < wait + 60.0
                endif
            endif
            if !keep
                who.Remove(k)
                if k < at.Length
                    at.Remove(k)
                endif
            endif
        endif
        k -= 1
    endwhile
EndFunction

; One of the game's own who gave up: out of the fight (out of the battle's faction only), no
; will to fight, hands up, then kneeling bound.
Function Calm(DPLC:Controller ctl, Actor akWho, Faction akFaction) global
    if !akWho || akWho.IsDead()
        return
    endif
    akWho.SetValue(Game.GetAggressionAV(), 0.0)
    akWho.SetValue(Game.GetConfidenceAV(), 0.0)
    if akFaction
        akWho.RemoveFromFaction(akFaction)
    endif
    akWho.StopCombat()
    HandsUp(ctl, akWho)
EndFunction

bool Function GiveUp(DPLC:Controller ctl, Actor akWho, bool abOurs) global
    if !akWho || akWho.IsDead()
        return false
    endif
    if abOurs
        akWho.StopCombat()
        akWho.RemoveFromAllFactions()
        akWho.SetValue(Game.GetAggressionAV(), 0.0)
        akWho.SetValue(Game.GetConfidenceAV(), 0.0)
        HandsUp(ctl, akWho)  ; then kneeling, hands tied (RestrainLater)
        ctl.PCaptivesOurs.Add(akWho)
    else
        ctl.PCaptivesVanilla.Add(akWho)  ; calmed and taken away in CheckCaptives
    endif
    return true
EndFunction

int Function TakeCaptives(DPLC:Controller ctl, bool abAll, bool abVanilla) global
    if !TakesCaptives(ctl, ctl.PBattle3DFaction) || !ctl.PBattle3DMarker
        return 0
    endif
    if !ctl.PCaptivesReady  ; an empty array tests false, so a flag
        ctl.PCaptivesOurs = new Actor[0]
        ctl.PCaptivesVanilla = new Actor[0]
        ctl.PCaptivesReady = true
    endif
    float reach = 1500.0
    if abAll
        reach = ctl.CAPTIVE_RANGE + 2000.0
    endif
    int taken = 0
    int k = 0
    while k < ctl.PEnemy3D.Length
        Actor a = ctl.PEnemy3D[k]
        if a && CanSurrender(ctl, a, ctl.PBattle3DFaction) && a.GetDistance(ctl.PBattle3DMarker) < reach && GiveUp(ctl, a, true)
            ctl.PEnemy3D[k] = None  ; not deleted with the battle, not counted as fighting
            taken += 1
        endif
        k += 1
    endwhile
    if abVanilla
        Faction who = Game.GetFormFromFile(DPLC:SettlementWar.FactionFormOf(ctl, ctl.PBattle3DFaction), "Fallout4.esm") as Faction
        ctl.PCaptivesFaction = who
        if who
            Actor[] vanilla = DPLC:SettlementWar.ActorsOf(ctl, DPLC:Plugin.SweepTargetsNear(ctl.PBattle3DMarker.GetPositionX(), ctl.PBattle3DMarker.GetPositionY(), ctl.CAPTIVE_RANGE, who))
            DPLC:Plugin.NoteDiagnostic("Captives found: " + vanilla.Length)  ; the list reached Papyrus
            k = 0
            while k < vanilla.Length
                ; the list now holds the whole faction around it: skip those already calmed
                if vanilla[k] && CanSurrender(ctl, vanilla[k], ctl.PBattle3DFaction) && vanilla[k].GetValue(Game.GetAggressionAV()) > 0.0 && ctl.PCaptivesVanilla.Find(vanilla[k]) < 0 && GiveUp(ctl, vanilla[k], false)
                    ; calmed and hands up at once, all of them, not one a tick after the fight
                    ; (seen 2026-11-28: they gave up and stood, the last ones for minutes)
                    Calm(ctl, vanilla[k], who)
                    taken += 1
                endif
                k += 1
            endwhile
        endif
    endif
    if taken > 0
        k = 0
        while k < ctl.POur3D.Length  ; stop shooting them
            if ctl.POur3D[k] && !ctl.POur3D[k].IsDead()
                ctl.POur3D[k].StopCombat()
            endif
            k += 1
        endwhile
        ctl.PCaptivesAt = ctl.PBattle3DMarker
        int zone = DPLC:Plugin.AddCaptives(ctl.PBattle3DMarker.GetPositionX(), ctl.PBattle3DMarker.GetPositionY(), taken as float, ctl.PBattle3DFaction)
        if zone >= 0
            Debug.Notification(taken + " of them give up. They will work at " + DPLC:Plugin.ZoneName(zone) + ".")
        else
            Debug.Notification(taken + " of them give up.")
        endif
    endif
    return taken
EndFunction

Function CheckCaptives(DPLC:Controller ctl, Actor akPlayer) global
    if !ctl.PCaptivesReady || (ctl.PCaptivesOurs.Length == 0 && ctl.PCaptivesVanilla.Length == 0)
        return
    endif
    int c = ctl.PCaptivesOurs.Length - 1
    while c >= 0
        Actor cap = ctl.PCaptivesOurs[c]
        if !cap || cap.IsDead()
            if cap && cap.IsDead()
                DPLC:Plugin.RecordCaptiveKilled(ctl.PBattle3DFaction, 1)
                cap.Disable()
                cap.Delete()
            endif
            ctl.PCaptivesOurs.Remove(c)
        endif
        c -= 1
    endwhile
    int cv = ctl.PCaptivesVanilla.Length - 1
    while cv >= 0
        Actor vcap = ctl.PCaptivesVanilla[cv]
        if vcap && vcap.IsDead() && vcap.GetValue(Game.GetAggressionAV()) <= 0.0
            DPLC:Plugin.RecordCaptiveKilled(ctl.PBattle3DFaction, 1)
            vcap.Disable()
            ctl.PCaptivesVanilla.Remove(cv)
        endif
        cv -= 1
    endwhile
    ; The game's own: one per tick, calmed, then taken away once out of sight.
    int v = 0
    bool stepped = false
    while !stepped && v < ctl.PCaptivesVanilla.Length
        Actor a = ctl.PCaptivesVanilla[v]
        if a && !a.IsDisabled() && !a.IsDead()
            stepped = true
            if a.GetValue(Game.GetAggressionAV()) > 0.0 || a.GetValue(Game.GetConfidenceAV()) > 0.0  ; not yet given up
                DPLC:Plugin.NoteDiagnostic("Captive calm: " + a.GetFormID())
                Calm(ctl, a, ctl.PCaptivesFaction)
                DPLC:Battle3D.StopFighting(ctl, ctl.POur3D)
            elseif !akPlayer.HasDetectionLOS(a) || akPlayer.GetDistance(a) > ctl.PLACE_SHOW
                DPLC:Plugin.NoteDiagnostic("Captive away: " + a.GetFormID())
                a.Disable()
            else
                stepped = false  ; still in sight: the next one
            endif
        endif
        v += 1
    endwhile
    if ctl.PCaptivesAt && akPlayer.GetDistance(ctl.PCaptivesAt) < ctl.PLACE_HIDE
        return
    endif
    int k = 0
    while k < ctl.PCaptivesOurs.Length
        if ctl.PCaptivesOurs[k]
            ctl.PCaptivesOurs[k].Disable()
            ctl.PCaptivesOurs[k].Delete()
        endif
        k += 1
    endwhile
    k = 0
    while k < ctl.PCaptivesVanilla.Length
        if ctl.PCaptivesVanilla[k] && !ctl.PCaptivesVanilla[k].IsDead()
            ctl.PCaptivesVanilla[k].Disable()  ; the game's own: taken away for good
        endif
        k += 1
    endwhile
    ctl.PCaptivesOurs = new Actor[0]
    ctl.PCaptivesVanilla = new Actor[0]
EndFunction

int Function DeadIn(DPLC:Controller ctl, Actor[] akGroup) global
    if !akGroup || akGroup.Length == 0
        return 0
    endif
    return DPLC:Plugin.GroupDead(akGroup)
EndFunction

bool Function GroupShouldBreak(DPLC:Controller ctl, Actor[] akGroup, string asFaction, bool abLeader) global
    if !FactionBreaks(ctl, asFaction) || akGroup.Length == 0
        return false
    endif
    if abLeader && akGroup[0] && akGroup[0].IsDead()
        return true
    endif
    return DeadIn(ctl, akGroup) * 2 >= akGroup.Length
EndFunction

Function BreakGroup(DPLC:Controller ctl, Actor[] akGroup, int aiSlot, ObjectReference akCenter, float afSide, bool abOrderly = false) global
    if !ctl.PFleeGoals || ctl.PFleeGoals.Length < 6
        ctl.PFleeGoals = new ObjectReference[6]
        ctl.PFleeSince = new float[6]
    endif
    ctl.PFleeSince[aiSlot] = Utility.GetCurrentRealTime()
    if !ctl.PFleeOrderly || ctl.PFleeOrderly.Length < 6
        ctl.PFleeOrderly = new bool[6]
    endif
    ctl.PFleeOrderly[aiSlot] = abOrderly
    if !ctl.PFleeTicks || ctl.PFleeTicks.Length < 6
        ctl.PFleeTicks = new int[6]
    endif
    ctl.PFleeTicks[aiSlot] = 0
    string routeFaction = ""
    if aiSlot == ctl.FLEE_ENEMY3D
        routeFaction = ctl.PBattle3DFaction
    elseif aiSlot == ctl.FLEE_SOS
        routeFaction = ctl.PActiveSOSFaction
    elseif aiSlot == ctl.FLEE_OCCUPIERS
        routeFaction = ctl.POccupyEnemy
    elseif aiSlot == ctl.FLEE_DEFENSE && ctl.PDefendNode != ""
        routeFaction = DPLC:Plugin.SettlementEnemy(ctl.PDefendNode)
    endif
    if routeFaction != ""
        DPLC:Plugin.RecordNerveRoute(routeFaction)
    endif
    ObjectReference goal = None
    if akCenter
        goal = DPLC:WorldData.SetMarker(ctl, ctl.PFleeGoals[aiSlot])
        ctl.PFleeGoals[aiSlot] = goal
    endif
    if goal
        float dist = ctl.FLED_DISTANCE + 1500.0
        goal.SetPosition(akCenter.GetPositionX() + dist * Math.Sin(afSide), akCenter.GetPositionY() + dist * Math.Cos(afSide), akCenter.GetPositionZ())
        DPLC:Ground.Settle(goal)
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
                a.SetValue(SpeedMultAV(ctl), ctl.FLEE_SPEED)
            elseif RunOff(ctl, a, goal)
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

Function KeepRetreating(DPLC:Controller ctl, Actor akWho, int aiSlot, Actor akPlayer, int aiIndex = 0) global
    if !ctl.PFleeOrderly || aiSlot < 0 || aiSlot >= ctl.PFleeOrderly.Length || !ctl.PFleeOrderly[aiSlot] || !ctl.PFleeGoals[aiSlot]
        return
    endif
    ; Not cornered: alternate bounding half falling back while covering half holds and shoots.
    if akWho.GetDistance(akPlayer) > ctl.CORNERED
        int tick = 0
        if ctl.PFleeTicks && aiSlot < ctl.PFleeTicks.Length
            tick = ctl.PFleeTicks[aiSlot]
        endif
        if (aiIndex + tick) % 2 == 0
            Var[] args = new Var[2]
            args[0] = ctl.PFleeGoals[aiSlot]
            args[1] = 1.0
            akWho.CallFunctionNoWait("PathToReference", args)
        endif
    endif
EndFunction

float Function BrokenFor(DPLC:Controller ctl, int aiSlot) global
    if aiSlot < 0 || !ctl.PFleeSince || aiSlot >= ctl.PFleeSince.Length
        return ctl.FLEE_FORCE
    endif
    float since = Utility.GetCurrentRealTime() - ctl.PFleeSince[aiSlot]
    if since < 0.0
        return ctl.FLEE_FORCE
    endif
    return since
EndFunction

int Function StillFighting(DPLC:Controller ctl, Actor[] akGroup, ObjectReference akCenter, bool abBroken, int aiSlot = -1) global
    float since = 0.0
    if abBroken
        since = BrokenFor(ctl, aiSlot)
        if aiSlot >= 0 && aiSlot < 6
            if !ctl.PFleeTicks || ctl.PFleeTicks.Length < 6
                ctl.PFleeTicks = new int[6]
            endif
            ctl.PFleeTicks[aiSlot] = ctl.PFleeTicks[aiSlot] + 1
        endif
    endif
    Actor player = DPLC:WorldData.Me(ctl)
    ; read once: each ctl.X is a call into the Controller, per fighter per tick otherwise
    float fled = ctl.FLED_DISTANCE
    float giveUp = ctl.FLEE_GIVE_UP
    float force = ctl.FLEE_FORCE
    int n = 0
    int k = 0
    while k < akGroup.Length
        Actor a = akGroup[k]
        if a && !a.IsDead() && !a.IsDisabled() && (!abBroken || a.GetDistance(akCenter) < fled)
            if abBroken && since >= giveUp && !player.HasDetectionLOS(a)
                a.Disable(true)
                DPLC:Plugin.NoteDiagnostic("A broken fighter stuck " + (since as int) + " s was taken off")
            elseif abBroken && since >= force
                ; Seen 2026-11-15 at Hangman's Alley: cornered in the alley they stood still,
                ; then vanished in front of the player. Cornered in view: they give up.
                if !ctl.PCaptivesReady
                    ctl.PCaptivesOurs = new Actor[0]
                    ctl.PCaptivesVanilla = new Actor[0]
                    ctl.PCaptivesReady = true
                endif
                if GiveUp(ctl, a, true)
                    akGroup[k] = None
                    ctl.PCaptivesAt = akCenter
                    DPLC:Plugin.NoteDiagnostic("A broken fighter cornered " + (since as int) + " s gave up")
                endif
            elseif abBroken && since < giveUp
                KeepRetreating(ctl, a, aiSlot, player, k)
                n += 1
            elseif abBroken && since >= giveUp && !a.IsInCombat()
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

Function CountEscapees(DPLC:Controller ctl, Actor[] akGroup, ObjectReference akCenter, string asFaction) global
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

Function AnnounceBreak(DPLC:Controller ctl, string asFaction, bool abLeaderDown) global
    if asFaction == "gunners"
        if abLeaderDown
            Debug.Notification("Their leader has been eliminated. The Gunners are falling back!")
        else
            Debug.Notification("The Gunners fall back in order!")
        endif
    else
        Debug.Notification("The " + asFaction + " break and run!")
    endif
EndFunction

float Function SideOfHome(DPLC:Controller ctl, ObjectReference akCenter, string asFaction) global
    float[] home = DPLC:Plugin.FactionHome(asFaction, akCenter.GetPositionX(), akCenter.GetPositionY())
    if home.Length < 2
        return Utility.RandomFloat(0.0, 360.0)
    endif
    return DPLC:DistantFX.HeadingOf(ctl, home[0] - akCenter.GetPositionX(), home[1] - akCenter.GetPositionY())
EndFunction

ActorBase Function GunnerRole(DPLC:Controller ctl, int aiIndex) global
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
        base = ctl.LvlGunner
    endif
    return base
EndFunction

Actor[] Function SpawnGroup(DPLC:Controller ctl, ObjectReference akCenter, string asFaction, int aiCount, float afSide, float afMin, float afMax, Actor akTarget, int aiFirstIndex = 0) global
    Actor[] squad = new Actor[0]
    if !akCenter || aiCount <= 0
        return squad
    endif
    ActorBase base = EnemyBase(ctl, asFaction)
    float[] spots = DPLC:Plugin.SpawnSpots(akCenter, aiCount, afSide, afMin, afMax)
    float cx = akCenter.GetPositionX()
    float cy = akCenter.GetPositionY()
    float cz = akCenter.GetPositionZ()
    ; Each kind of man placed in one DLL call (Gunners: boss, sniper, shotgun, rifle).
    float[] q0 = new float[0]
    float[] q1 = new float[0]
    float[] q2 = new float[0]
    float[] q3 = new float[0]
    int k = 0
    while k < aiCount
        float dx = 0.0
        float dy = 0.0
        if k * 2 + 1 < spots.Length
            dx = spots[k * 2]
            dy = spots[k * 2 + 1]
        else
            float angle = Utility.RandomFloat(0.0, 360.0)
            if afSide < 360.0
                angle = afSide + Utility.RandomFloat(-40.0, 40.0)
            endif
            float dist = Utility.RandomFloat(afMin, afMax)
            ; Heading: 0 north (+y), clockwise.
            dx = dist * Math.Sin(angle)
            dy = dist * Math.Cos(angle)
        endif
        float face = DPLC:DistantFX.HeadingOf(ctl, -dx, -dy)
        int slot = 0
        if asFaction == "gunners"
            slot = GunnerSlot(aiFirstIndex + k)
        endif
        if slot == 1
            DPLC:Ground.AddSpot(q1, cx + dx, cy + dy, cz, face)
        elseif slot == 2
            DPLC:Ground.AddSpot(q2, cx + dx, cy + dy, cz, face)
        elseif slot == 3
            DPLC:Ground.AddSpot(q3, cx + dx, cy + dy, cz, face)
        else
            DPLC:Ground.AddSpot(q0, cx + dx, cy + dy, cz, face)
        endif
        k += 1
    endwhile
    int s = 0
    while s < 4
        float[] q = q0
        ActorBase who = base
        if s == 1
            q = q1
        elseif s == 2
            q = q2
        elseif s == 3
            q = q3
        endif
        if asFaction == "gunners"
            who = GunnerRole(ctl, GunnerSlotIndex(s))
        endif
        if q.Length >= 4
            Actor[] men = DPLC:Ground.SpawnMen(who, q, akCenter)
            int m = 0
            while m < men.Length
                if akTarget
                    men[m].StartCombat(akTarget)
                endif
                squad.Add(men[m])
                m += 1
            endwhile
        endif
        s += 1
    endwhile
    return squad
EndFunction

; GunnerRole's kinds: 0 boss (the first), 1 sniper (the second), 2 shotgun (every third), 3 rifle.
int Function GunnerSlot(int aiIndex) global
    if aiIndex == 0
        return 0
    elseif aiIndex == 1
        return 1
    elseif aiIndex % 3 == 0
        return 2
    endif
    return 3
EndFunction

; An index GunnerRole gives that kind for.
int Function GunnerSlotIndex(int aiSlot) global
    if aiSlot == 2
        return 3
    elseif aiSlot == 3
        return 2
    endif
    return aiSlot
EndFunction

ActorBase Function EnemyBase(DPLC:Controller ctl, string asFaction) global
    int id = 0
    if asFaction == "gunners"
        return ctl.LvlGunner
    elseif asFaction == "supermutants"
        return ctl.LvlSuperMutant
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
    elseif asFaction == "machines"
        int[] bots = new int[5]
        bots[0] = 0x00186E01  ; LvlProtectron_Hostile
        bots[1] = 0x000E9293  ; LvlMrGutsy
        bots[2] = 0x000EF3F2  ; LvlAssaultron
        bots[3] = 0x001DFE13  ; LvlMrHandy_RandomHostile
        bots[4] = 0x000F8617  ; LvlSentryBot
        id = bots[Utility.RandomInt(0, 4)]
    elseif asFaction == "triggermen"
        id = 0x00083AD6  ; LvlTriggerman
    elseif asFaction == "brotherhood"
        if Utility.RandomInt(0, 1) == 0
            id = 0x0007533C  ; LvlBoSSoldier_CombatArmor_Semi
        else
            id = 0x0016015D  ; LvlBoSSoldier_CombatArmor_Auto
        endif
    elseif asFaction == "railroad"
        id = 0x0017FCE8  ; LvlRRagent
    elseif asFaction == "institute"
        id = 0x001681C7  ; LvlSynth_Institute
    elseif asFaction == "critters"
        int[] beasts = new int[4]
        beasts[0] = 0x0003D628  ; LvlViciousDog
        beasts[1] = 0x000342C9  ; LvlMolerat
        beasts[2] = 0x0002866E  ; LvlBloodbug
        beasts[3] = 0x0003320A  ; LvlBloatfly
        id = beasts[Utility.RandomInt(0, 3)]
    endif
    ActorBase base = None
    if id != 0
        base = Game.GetFormFromFile(id, "Fallout4.esm") as ActorBase
    endif
    if !base
        base = ctl.LvlRaider
    endif
    return base
EndFunction

Scriptname DPLC:Battle3D Hidden
{Modular helper extracted from DPLC:Controller.}

bool Function KindIn3D(DPLC:Controller ctl, int aiKind) global
    return aiKind == 1 || aiKind == 2 || aiKind == ctl.BATTLE_POST_ASSAULT || aiKind == ctl.BATTLE_DIVERSION
EndFunction

Function CheckLyingLow(DPLC:Controller ctl) global
    if ctl.PBattle3DId != 0
        return
    endif
    if ctl.PLyingLowBattle != 0
        int sprung = DPLC:Plugin.PollInstantNightRaid()
        float[] s = DPLC:Plugin.BattleState(ctl.PLyingLowBattle)
        if s.Length < 7
            ; settled (the player cleared it: they hold it now, the held camp shows them)
            int k = 0
            while ctl.PLyingLowMen && k < ctl.PLyingLowMen.Length
                if ctl.PLyingLowMen[k] && !ctl.PLyingLowMen[k].IsDead()
                    ctl.PLyingLowMen[k].SetValue(Game.GetAggressionAV(), 1.0)
                    ctl.PLyingLowMen[k].EvaluatePackage()  ; back to their own package: they stand up
                    Linger(ctl, ctl.PLyingLowMen[k])  ; gone once out of his sight
                endif
                k += 1
            endwhile
            ctl.PLyingLowMen = new Actor[0]
            ctl.PLyingLowBattle = 0
        elseif s[6] < 0.5
            if sprung == ctl.PLyingLowBattle
                Debug.Notification("The General opened fire. We follow!")
            endif
            HandOverLyingLow(ctl)  ; dark, or already sprung: they go in
        elseif !ctl.PTickOutdoors || DPLC:WorldData.PlayerDist(ctl, ctl.PLyingLowX, ctl.PLyingLowY) > ctl.LIE_LOW_HIDE
            HideLyingLow(ctl)
        elseif (sprung == ctl.PLyingLowBattle || (DPLC:WorldData.PlayerDist(ctl, ctl.PLyingLowX, ctl.PLyingLowY) <= ctl.LIE_LOW_GO_IN && DPLC:WorldData.Me(ctl).IsInCombat())) && DPLC:Plugin.GoInNow(ctl.PLyingLowBattle)
            Debug.Notification("The General opened fire. We follow!")
            HandOverLyingLow(ctl)
        endif
        return
    endif
    if !ctl.PTickOutdoors || !DPLC:Plugin.HasLyingLowBattle()
        return
    endif
    int[] ids = DPLC:Plugin.BattleIds()
    int i = 0
    while i < ids.Length
        float[] s = DPLC:Plugin.BattleState(ids[i])
        if s.Length >= 7 && s[6] > 0.5 && KindIn3D(ctl, s[2] as int) && DPLC:WorldData.PlayerDist(ctl, s[0], s[1]) <= ctl.LIE_LOW_SHOW
            ShowLyingLow(ctl, ids[i], s)
            return
        endif
        i += 1
    endwhile
EndFunction

Function ShowLyingLow(DPLC:Controller ctl, int aiBattle, float[] afState) global
    ctl.PLyingLowAnchor = DPLC:WorldData.SetMarker(ctl, ctl.PLyingLowAnchor)
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    if !ctl.PLyingLowAnchor || !soldier
        return
    endif
    ctl.PLyingLowBattle = aiBattle
    ctl.PLyingLowX = afState[0]
    ctl.PLyingLowY = afState[1]
    float side = DPLC:DistantFX.HeadingOf(ctl, ctl.PTickX - ctl.PLyingLowX, ctl.PTickY - ctl.PLyingLowY)  ; on the player's side
    ctl.PLyingLowAnchor.SetPosition(ctl.PLyingLowX + ctl.LIE_LOW_DIST * Math.Sin(side), ctl.PLyingLowY + ctl.LIE_LOW_DIST * Math.Cos(side), ctl.PTickZ)
    DPLC:Ground.Settle(ctl.PLyingLowAnchor)
    int cap = DPLC:Plugin.Battle3DMax()
    if cap < 4
        cap = ctl.BATTLE3D_MAX
    endif
    int count = Math.Ceiling(afState[3])
    if count > cap
        count = cap
    endif
    ctl.PLyingLowMen = new Actor[0]
    ActorValue temper = Game.GetAggressionAV()
    float ax = ctl.PLyingLowAnchor.GetPositionX()
    float ay = ctl.PLyingLowAnchor.GetPositionY()
    float az = ctl.PLyingLowAnchor.GetPositionZ()
    float[] spots = new float[0]
    int k = 0
    while k < count
        DPLC:Ground.AddSpot(spots, ax + Utility.RandomFloat(-300.0, 300.0), ay + Utility.RandomFloat(-300.0, 300.0), az, side + 180.0)
        k += 1
    endwhile
    Actor[] men = DPLC:Ground.SpawnMen(soldier, spots, ctl.PLyingLowAnchor)
    k = 0
    while k < men.Length
        men[k].SetValue(temper, 0.0)  ; they keep quiet; StartFighting makes them aggressive again
        men[k].StartSneaking()
        ctl.PLyingLowMen.Add(men[k])
        k += 1
    endwhile
    DPLC:Plugin.NoteDiagnostic("Night raid lying low: battle " + aiBattle + ", " + ctl.PLyingLowMen.Length + " men")
EndFunction

Function HandOverLyingLow(DPLC:Controller ctl) global
    if !ctl.PHandOver
        ctl.PHandOver = new Actor[0]
    endif
    int k = 0
    while ctl.PLyingLowMen && k < ctl.PLyingLowMen.Length
        if ctl.PLyingLowMen[k] && !ctl.PLyingLowMen[k].IsDead()
            ctl.PHandOver.Add(ctl.PLyingLowMen[k])
        endif
        k += 1
    endwhile
    ctl.PLyingLowMen = new Actor[0]
    ctl.PLyingLowBattle = 0
EndFunction

Function HideLyingLow(DPLC:Controller ctl) global
    int k = 0
    while ctl.PLyingLowMen && k < ctl.PLyingLowMen.Length
        if ctl.PLyingLowMen[k]
            if !ctl.PLyingLowMen[k].IsDead()
                DPLC:Plugin.UnregisterSoldier3D(ctl.PLyingLowMen[k])
            endif
            ctl.PLyingLowMen[k].Disable()
            ctl.PLyingLowMen[k].Delete()
        endif
        k += 1
    endwhile
    ctl.PLyingLowMen = new Actor[0]
    ctl.PLyingLowBattle = 0
EndFunction

Function CheckBattle3D(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    bool outdoors = ctl.PTickOutdoors
    CheckLingering(ctl, player)
    DPLC:MoraleAndCrowd.RestrainLater(ctl)  ; hands up a while ago: down on the knees now
    DPLC:MoraleAndCrowd.TidyFleeCrowd(ctl)
    KeepWithdrawing(ctl)
    if ctl.PBattle3DId == 0
        ClearDead3D(ctl, player)
        DPLC:MoraleAndCrowd.CheckCaptives(ctl, player)
        if outdoors
            int[] ids = DPLC:Plugin.BattleIds()
            int i = 0
            while i < ids.Length
                float[] s = DPLC:Plugin.BattleState(ids[i])
                ; s[6]: a night raid lying low until dark (seen 2026-11-13: ordered at night,
                ; the army arrived after dawn and went in by day)
                ; s[7]: those of theirs inside the place; with only them left the fight is
                ; inside, not in the yard (nothing to spawn outdoors)
                bool yardLeft = s.Length < 8 || s[4] - s[7] >= 0.5
                bool near = s.Length >= 7 && DPLC:WorldData.PlayerDist(ctl, s[0], s[1]) <= ctl.BATTLE3D_TAKE
                if ids[i] != ctl.PBattle3DLeft && s.Length >= 7 && s[6] < 0.5 && yardLeft && KindIn3D(ctl, s[2] as int) && near
                    StartBattle3D(ctl, ids[i], s, player)
                    return
                elseif near && !yardLeft && s[7] >= 0.5
                    YardTakenSweep(ctl, ids[i])
                    InsideCall(ctl, ids[i], false)  ; reminded now and then while he is near
                endif
                i += 1
            endwhile
        endif
        ; A column that arrived with no 3D battle to join: into the liberation fight if one
        ; is on, else it stays until it is out of sight.
        int h = 0
        while ctl.PHandOver && h < ctl.PHandOver.Length
            if ctl.POccupiedNode != "" && ctl.POccupierActors.Length > 0 && ctl.PHandOver[h] && !ctl.PHandOver[h].IsDead()
                if !ctl.POccupyAllies
                    ctl.POccupyAllies = new Actor[0]
                endif
                ctl.POccupyAllies.Add(ctl.PHandOver[h])
            else
                Linger(ctl, ctl.PHandOver[h])
            endif
            h += 1
        endwhile
        if ctl.POccupiedNode != "" && ctl.POccupyAllies && ctl.POccupyAllies.Length > 0
            StartFighting(ctl, ctl.POccupyAllies, ctl.POccupierActors)
        endif
        ctl.PHandOver = new Actor[0]
        return
    endif
    float[] now3D = DPLC:Plugin.BattleState(ctl.PBattle3DId)
    if now3D.Length < 6
        EndBattle3D(ctl)  ; settled meanwhile (a retreat order, the sim)
        return
    endif
    if RunPlan3D(ctl, player)
        return  ; the plan settled it (hit and run pulled out)
    endif
    ; read once: each ctl.X is a call into the Controller (these do not change below)
    string side3D = ctl.PBattle3DFaction
    int plan = ctl.PBattle3DPlan
    ObjectReference marker = ctl.PBattle3DMarker
    int battle = ctl.PBattle3DId
    ; Seen in game 2026-11-11 (encircle at the USS Riptide): men set down on the far
    ; side stood still, their enemy out of sight across the water. Every few ticks
    ; those not fighting walk in on the target (not while a plan holds them back).
    ctl.PCloseInTicks += 1
    if ctl.PCloseInTicks >= 3
        ctl.PCloseInTicks = 0
        bool closing = plan == ctl.PLAN_ENCIRCLE || plan == ctl.PLAN_FRONTAL
        closing = closing || ((plan == ctl.PLAN_FLANK || plan == ctl.PLAN_BARRAGE) && ctl.PBattle3DPhase >= 1)
        if closing && !ctl.POur3DBroken
            CloseIn(ctl, ctl.POur3D)
        endif
    endif
    ; Each group counted once a tick, in one DLL call each (seen 2026-11-21: asking every
    ; fighter in turn cost 0.4-0.55 s a tick, each call waiting for a frame).
    Actor[] enemy3D = ctl.PEnemy3D
    Actor[] yardVanilla = ctl.PYardVanilla
    Actor[] our3D = ctl.POur3D
    Actor[] reserve3D = ctl.PReserve3D
    float fled = ctl.FLED_DISTANCE
    float[] es = DPLC:Plugin.GroupStatus(enemy3D, marker, fled)  ; [dead, alive, near, leader dead]
    float[] os = DPLC:Plugin.GroupStatus(our3D, marker, fled)
    int enemyDead = 0
    int ourDead = 0
    if es.Length >= 4
        enemyDead = es[0] as int
    endif
    if os.Length >= 4
        ourDead = os[0] as int
    endif
    int vanillaDead = 0
    int vanillaNear = 0
    if yardVanilla && yardVanilla.Length > 0
        float[] vs = DPLC:Plugin.GroupStatus(yardVanilla, marker, fled)
        if vs.Length >= 4
            vanillaDead = vs[0] as int
            vanillaNear = vs[2] as int
        endif
    endif
    ; Morale on both sides. Encircled, they cannot run (unless they saw it coming).
    bool trapped = plan == ctl.PLAN_ENCIRCLE && !ctl.PBattle3DReady
    ; they break when this share of them is down (their defense plan: dug in 0.75, a rabble 0.3)
    float theirBreak = ctl.PBattle3DTheirBreak
    if theirBreak <= 0.0
        theirBreak = 0.5
    endif
    bool enemyBreaks = DPLC:MoraleAndCrowd.FactionBreaks(ctl, side3D) && enemy3D.Length > 0 && ((side3D == "gunners" && es.Length >= 4 && es[3] > 0.5 && theirBreak < 0.7) || enemyDead >= enemy3D.Length * theirBreak)
    if !ctl.PEnemy3DBroken && !trapped && enemyBreaks
        ctl.PEnemy3DBroken = true
        DPLC:MoraleAndCrowd.TakeCaptives(ctl, false, false)  ; those close by give up, the rest run
        bool orderly = side3D == "gunners" && !GunnersRout(ctl)
        DPLC:MoraleAndCrowd.BreakGroup(ctl, ctl.PEnemy3D, ctl.FLEE_ENEMY3D, marker, DPLC:MoraleAndCrowd.SideOfHome(ctl, marker, side3D), orderly)
        if side3D == "gunners" && !orderly
            Debug.Notification("The Gunners' line falls apart. They scatter!")
        else
            DPLC:MoraleAndCrowd.AnnounceBreak(ctl, side3D, side3D == "gunners" && es.Length >= 4 && es[3] > 0.5)
        endif
    endif
    bool ourBroken = ctl.POur3DBroken
    float ourBreak = ctl.PBattle3DOurBreak  ; how we defend: dug in we hold on longer
    if ourBreak <= 0.0
        ourBreak = 0.5
    endif
    if !ourBroken && our3D.Length > 0 && ourDead >= our3D.Length * ourBreak && now3D[5] < ctl.ESCORT_BREAK_MORALE
        ctl.POur3DBroken = true
        ourBroken = true
        DPLC:MoraleAndCrowd.BreakGroup(ctl, our3D, ctl.FLEE_OURS3D, marker, ctl.PBattle3DOurSide)
        Debug.Notification("Our men break and run!")
    endif
    float oursLost = 0.0
    float enemyLost = 0.0
    if our3D.Length > 0
        oursLost = ctl.PBattle3DOurs * (ourDead as float / our3D.Length as float)
    endif
    int totalTrackedEnemy = enemy3D.Length
    if yardVanilla
        totalTrackedEnemy += yardVanilla.Length
    endif
    if totalTrackedEnemy > 0
        enemyLost = ctl.PBattle3DEnemy * ((enemyDead + vanillaDead) as float / totalTrackedEnemy as float)
    endif
    ShowLosses3D(ctl, oursLost, enemyLost)
    oursLost -= ctl.PBattle3DOursShown  ; the result reports only what is not yet shown
    if oursLost < 0.0
        oursLost = 0.0
    endif
    enemyLost -= ctl.PBattle3DEnemyShown
    if enemyLost < 0.0
        enemyLost = 0.0
    endif
    ; Still fighting: alive and not taken off; a broken group goes one by one (who ran,
    ; who gave up, who is still near), as before. Include surviving vanilla yard enemies
    ; tracked at battle start so the yard is not declared won while they still hold rooftops/balconies.
    int theirs = 0
    if ctl.PEnemy3DBroken
        theirs = DPLC:MoraleAndCrowd.StillFighting(ctl, enemy3D, marker, true, ctl.FLEE_ENEMY3D)
    elseif es.Length >= 4
        theirs = es[1] as int
    endif
    if vanillaNear > 0
        if theirs == 0 && !ourBroken && ctl.PCloseInTicks == 0
            StartFighting(ctl, our3D, yardVanilla)
            StartFighting(ctl, yardVanilla, our3D)
        endif
        theirs += vanillaNear
    endif
    int ours = 0
    if ourBroken
        ours = DPLC:MoraleAndCrowd.StillFighting(ctl, our3D, marker, true, ctl.FLEE_OURS3D)
    elseif os.Length >= 4
        ours = os[1] as int
    endif
    if reserve3D.Length > 0
        ours += reserve3D.Length - DPLC:MoraleAndCrowd.DeadIn(ctl, reserve3D)
    endif
    if theirs == 0
        DPLC:MoraleAndCrowd.TakeCaptives(ctl, true, true)  ; won: the living near it give up, the game's own too
        if ctl.PEnemy3DBroken
            DPLC:MoraleAndCrowd.CountEscapees(ctl, ctl.PEnemy3D, marker, side3D)
        endif
        float remEnemy = ctl.PBattle3DEnemy - ctl.PBattle3DEnemyShown
        if remEnemy < 0.0
            remEnemy = 0.0
        endif
        DPLC:Plugin.ResolveBattle3D(battle, oursLost, remEnemy, 1)
        if DPLC:Plugin.BattleState(battle).Length > 0  ; still going: they hold out inside
            InsideCall(ctl, battle, true)
        endif
        EndBattle3D(ctl)
    elseif ours == 0
        int result = 2
        if ctl.POur3DBroken
            result = 3
        endif
        DPLC:Plugin.ResolveBattle3D(battle, oursLost, enemyLost, result)
        EndBattle3D(ctl)
    elseif player.GetDistance(marker) > ctl.BATTLE3D_LEAVE || !outdoors
        DPLC:Plugin.ResolveBattle3D(battle, oursLost, enemyLost, 0)  ; he left: the rounds go on
        Debug.Notification("You left battle #" + battle + ". The men fight on without you.")
        EndBattle3D(ctl)
    endif
EndFunction

; The yard was won while the player was away (the war's rounds): the game's own of theirs
; still standing outdoors round the place lost it, they are found dead (seen 2026-11-21 at
; Andrew Station: "they hold out inside", and the raiders were still in the yard).
Function YardTakenSweep(DPLC:Controller ctl, int aiBattle) global
    int zone = DPLC:Plugin.BattleZone(aiBattle)
    float[] area = DPLC:Plugin.ZoneArea(zone)
    if area.Length < 3
        return
    endif
    Faction who = Game.GetFormFromFile(DPLC:SettlementWar.FactionFormOf(ctl, DPLC:Plugin.BattleFactionOf(aiBattle)), "Fallout4.esm") as Faction
    if !who
        return
    endif
    Actor[] targets = DPLC:SettlementWar.ActorsOf(ctl, DPLC:Plugin.SweepTargetsNear(area[0], area[1], area[2] * 1.5 + 1500.0, who))
    int killed = DPLC:SettlementWar.KillAll(ctl, targets, DPLC:SettlementWar.IsCreatureFaction(ctl, DPLC:Plugin.BattleFactionOf(aiBattle)), ctl.SWEEP_KILLS_PER_TICK)
    if killed > 0
        DPLC:Plugin.NoteDiagnostic("Battle #" + aiBattle + ": the yard was ours already, " + killed + " of theirs outdoors found dead")
    endif
EndFunction

Function ShowLosses3D(DPLC:Controller ctl, float afOursLost, float afEnemyLost) global
    float ours = afOursLost - ctl.PBattle3DOursShown
    float theirs = afEnemyLost - ctl.PBattle3DEnemyShown
    if ours < 0.01 && theirs < 0.01
        return
    endif
    if ours < 0.0
        ours = 0.0
    endif
    if theirs < 0.0
        theirs = 0.0
    endif
    if DPLC:Plugin.Battle3DLosses(ctl.PBattle3DId, ours, theirs)
        ctl.PBattle3DOursShown += ours
        ctl.PBattle3DEnemyShown += theirs
    endif
EndFunction

bool Function GunnersRout(DPLC:Controller ctl) global
    float theirs = 0.0
    float ours = 0.0
    if ctl.PEnemy3D.Length > 0
        theirs = DPLC:MoraleAndCrowd.DeadIn(ctl, ctl.PEnemy3D) as float / ctl.PEnemy3D.Length as float
    endif
    if ctl.POur3D.Length > 0
        ours = DPLC:MoraleAndCrowd.DeadIn(ctl, ctl.POur3D) as float / ctl.POur3D.Length as float
    endif
    float chance = 0.1 + 0.8 * (theirs - ours)
    if ctl.PEnemy3D.Length > 0 && ctl.PEnemy3D[0] && ctl.PEnemy3D[0].IsDead()
        chance += 0.2  ; the leader is down
    endif
    if !ctl.PBattle3DReady && (ctl.PBattle3DPlan == ctl.PLAN_FLANK || ctl.PBattle3DPlan == ctl.PLAN_AMBUSH || ctl.PBattle3DPlan == ctl.PLAN_NIGHT || ctl.PBattle3DPlan == ctl.PLAN_ENCIRCLE)
        chance += 0.15
    endif
    if chance > 0.75
        chance = 0.75
    elseif chance < 0.05
        chance = 0.05
    endif
    return Utility.RandomFloat(0.0, 1.0) < chance
EndFunction

string Function SendBattlePlan(DPLC:Controller ctl, int aiBattle, int aiPlan) global
    if aiBattle <= 0 || !DPLC:Plugin.OrderPlan(aiBattle, aiPlan)
        return ""
    endif
    if aiBattle == ctl.PBattle3DId
        Plan3DNow(ctl, aiPlan)
        return "New plan: " + DPLC:Plugin.PlanName(aiPlan) + ". The men change at once."
    endif
    return "New plan sent by radio: " + DPLC:Plugin.PlanName(aiPlan) + "."
EndFunction

string Function SendRetreat(DPLC:Controller ctl, int aiBattle) global
    if aiBattle <= 0 || !DPLC:Plugin.OrderRetreat(aiBattle)
        return ""
    endif
    if aiBattle == ctl.PBattle3DId
        Retreat3DNow(ctl)
        return "Retreat! The men fall back."
    endif
    return "Retreat ordered by radio."
EndFunction

string Function SendReinforcements(DPLC:Controller ctl, int aiBattle) global
    float went = 0.0
    if aiBattle > 0
        went = DPLC:Plugin.ReinforceBattle(aiBattle, 5.0)
    endif
    if went <= 0.0
        return "No reinforcements: the reserve is empty, or this battle takes none."
    endif
    if aiBattle == ctl.PBattle3DId
        Reinforce3DNow(ctl, went)
        return (went as int) + " more Minutemen join the fight."
    endif
    if ctl.PDefendEngaged && aiBattle == ctl.PDefendBattle && ctl.PDefendNode != ""
        DPLC:Agents.SettlementRelief3D(ctl, ctl.PDefendNode, went)
        return (went as int) + " more Minutemen join the fight."
    endif
    return (went as int) + " more Minutemen join the battle."
EndFunction

Function Plan3DNow(DPLC:Controller ctl, int aiPlan) global
    ctl.PBattle3DPlan = aiPlan
    if ctl.PBattle3DPlan == ctl.PLAN_NIGHT && !IsNight(ctl)
        ctl.PBattle3DPlan = ctl.PLAN_FRONTAL
    endif
    ctl.PBattle3DPhase = 0
    ctl.PBattle3DStartTime = Utility.GetCurrentRealTime()
    AddAll(ctl, ctl.POur3D, ctl.PReserve3D)
    ctl.PReserve3D = new Actor[0]
    if ctl.PBattle3DPlan != ctl.PLAN_SIEGE && ctl.PBattle3DPlan != ctl.PLAN_AMBUSH
        StartFighting(ctl, ctl.POur3D, ctl.PEnemy3D)
    endif
    Debug.Notification("Battle #" + ctl.PBattle3DId + ": new plan, " + DPLC:Plugin.PlanName(aiPlan) + ".")
EndFunction

Function Retreat3DNow(DPLC:Controller ctl) global
    if ctl.PBattle3DId == 0
        return
    endif
    AddAll(ctl, ctl.POur3D, ctl.PReserve3D)
    ctl.PReserve3D = new Actor[0]
    float oursLost = 0.0
    float enemyLost = 0.0
    if ctl.POur3D.Length > 0
        oursLost = ctl.PBattle3DOurs * (DPLC:MoraleAndCrowd.DeadIn(ctl, ctl.POur3D) as float / ctl.POur3D.Length as float)
    endif
    if ctl.PEnemy3D.Length > 0
        enemyLost = ctl.PBattle3DEnemy * (DPLC:MoraleAndCrowd.DeadIn(ctl, ctl.PEnemy3D) as float / ctl.PEnemy3D.Length as float)
    endif
    Withdraw(ctl, ctl.POur3D, ctl.PBattle3DOurSide, ctl.RETREAT_DISTANCE)
    DPLC:Plugin.NoteDiagnostic("Battle #" + ctl.PBattle3DId + " 3D: retreat, " + ctl.PWithdrawing.Length + " men fall back (package: " + (DPLC:MoraleAndCrowd.FleeCrowd(ctl) != None) + ")")
    Debug.Notification("Battle #" + ctl.PBattle3DId + ": our men fall back.")
    ; Seen in game 2026-11-14: right after the retreat the same battle was taken into
    ; 3D again (the player still there), with fresh men who did not run and the plan's
    ; opening line again. A battle we pulled out of is not taken again.
    ctl.PBattle3DLeft = ctl.PBattle3DId
    DPLC:Plugin.ResolveBattle3D(ctl.PBattle3DId, oursLost - ctl.PBattle3DOursShown, enemyLost - ctl.PBattle3DEnemyShown, 0)
    EndBattle3D(ctl)
EndFunction

Function Reinforce3DNow(DPLC:Controller ctl, float afMen) global
    int cap = DPLC:Plugin.Battle3DMax()
    if cap < 4
        cap = ctl.BATTLE3D_MAX
    endif
    int alive = DPLC:MoraleAndCrowd.StillFighting(ctl, ctl.POur3D, ctl.PBattle3DMarker, ctl.POur3DBroken, ctl.FLEE_OURS3D)
    int n = Math.Ceiling(afMen)
    if alive + n > cap
        n = cap - alive
    endif
    ctl.PBattle3DOurs += afMen
    if n > 0
        Actor[] fresh = SpawnOurs(ctl, n, ctl.PBattle3DOurSide, 25.0, 1800.0, 2500.0)
        DPLC:AmbientWorld3D.AssignNamedSoldiers(fresh, DPLC:Plugin.BattleZone(ctl.PBattle3DId), DPLC:Plugin.BattlePlace(ctl.PBattle3DId), ctl.PBattle3DId, 2)
        AddAll(ctl, ctl.POur3D, fresh)
        StartFighting(ctl, fresh, ctl.PEnemy3D)
        Debug.Notification("Battle #" + ctl.PBattle3DId + ": " + n + " more Minutemen come in.")
    endif
EndFunction

Function StartBattle3D(DPLC:Controller ctl, int aiBattle, float[] afState, Actor akPlayer) global
    ctl.PBattle3DMarker = DPLC:WorldData.SetMarker(ctl, ctl.PBattle3DMarker)
    if !ctl.PBattle3DMarker || !DPLC:Plugin.TakeBattle3D(aiBattle)
        return
    endif
    ctl.PBattle3DOursShown = 0.0
    ctl.PBattle3DEnemyShown = 0.0
    ctl.PBattle3DMarker.SetPosition(afState[0], afState[1], ctl.PTickZ)
    DPLC:Ground.Settle(ctl.PBattle3DMarker)
    ctl.PBattle3DId = aiBattle
    ctl.PBattle3DFaction = DPLC:Plugin.BattleFactionOf(aiBattle)
    ctl.PBattle3DOurs = afState[3]
    ctl.PBattle3DEnemy = afState[4]
    ctl.POur3DBroken = false
    ctl.PEnemy3DBroken = false
    int cap = DPLC:Plugin.Battle3DMax()  ; balance.json battle3DMax (as big as the PC takes)
    if cap < 4
        cap = ctl.BATTLE3D_MAX
    endif
    int ourCount = Math.Ceiling(ctl.PBattle3DOurs)
    ; Only those of theirs in the yard come out; those inside their place wait there (the
    ; game's own people inside), for our men and the player to clear.
    float inside = 0.0
    if afState.Length >= 8
        inside = afState[7]
        ctl.PBattle3DEnemy = afState[4] - inside
    endif
    int theirCount = Math.Ceiling(ctl.PBattle3DEnemy)
    if inside >= 0.5
        DPLC:Plugin.NoteDiagnostic("Battle #" + aiBattle + " 3D: " + (afState[4] as int) + " of theirs, " + (inside as int) + " inside the place")
        ; say it at once (seen 2026-11-22: nothing told the player the rest were inside)
        Debug.Notification("Battle #" + aiBattle + ": " + (inside as int) + " of them hold out inside " + BattlePlaceTitle(ctl, aiBattle) + ". Clear the yard, then go in.")
    endif
    if ourCount > cap
        ourCount = cap
    endif
    ; Seen 2026-11-15 at Faneuil Hall: the game's own mutants there fought too, on top of
    ; the ones spawned for the battle. Those already there count: only the rest come.
    Faction home = Game.GetFormFromFile(DPLC:SettlementWar.FactionFormOf(ctl, ctl.PBattle3DFaction), "Fallout4.esm") as Faction
    int already = 0
    Actor[] there = new Actor[0]
    if home
        there = DPLC:SettlementWar.ActorsOf(ctl, DPLC:Plugin.SweepTargetsNear(afState[0], afState[1], 3000.0, home))
        int t = 0
        while t < there.Length
            if there[t] && !there[t].IsDead()
                already += 1
            endif
            t += 1
        endwhile
    endif
    ; More of the game's own standing there than the war has left in the yard (our men's
    ; rounds before the player came): the rest are found dead, so the yard holds what the
    ; war counts (at least two come, to be watched).
    int keep = theirCount - 2
    if keep < 0
        keep = 0
    endif
    if already > keep
        Actor[] dead = new Actor[0]
        int d = 0
        while d < there.Length && dead.Length < already - keep
            if there[d] && !there[d].IsDead()
                dead.Add(there[d])
            endif
            d += 1
        endwhile
        int gone = DPLC:SettlementWar.KillAll(ctl, dead, DPLC:SettlementWar.IsCreatureFaction(ctl, ctl.PBattle3DFaction))
        DPLC:Plugin.NoteDiagnostic("Battle #" + aiBattle + " 3D: " + gone + " of the game's own found dead (the war has " + theirCount + " in the yard)")
        already -= gone
    endif
    ; Track surviving vanilla enemies in the yard separately (never Delete() vanilla refs).
    ctl.PYardVanilla = new Actor[0]
    int v = 0
    while v < there.Length
        if there[v] && !there[v].IsDead() && !there[v].IsDisabled()
            ctl.PYardVanilla.Add(there[v])
        endif
        v += 1
    endwhile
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
    ctl.PBattle3DPlan = ctl.PLAN_FRONTAL
    ctl.PBattle3DReady = false
    if info.Length >= 5
        ctl.PBattle3DPlan = info[0] as int
        ctl.PBattle3DReady = info[2] > 0.5 || Utility.RandomFloat(0.0, 1.0) < info[4]
    endif
    if ctl.PBattle3DPlan == ctl.PLAN_NIGHT && !IsNight(ctl)
        ctl.PBattle3DPlan = ctl.PLAN_FRONTAL  ; no dark to hide in
    endif
    DPLC:Plugin.NoteDiagnostic("Battle #" + aiBattle + " 3D: plan " + DPLC:Plugin.PlanName(ctl.PBattle3DPlan) + ", they were ready: " + ctl.PBattle3DReady)
    ctl.PBattle3DPhase = 0
    ctl.PBattle3DStartTime = Utility.GetCurrentRealTime()
    ctl.PBattle3DLastSally = ctl.PBattle3DStartTime
    ctl.PReserve3D = new Actor[0]
    ClearFallBackGoals(ctl)
    ; Where the fight stands (2026-12-04, testers: "we came late and our men spawned in front
    ; of us"): our men are on the side they marched from (our nearest settlement), not on the
    ; player's side, and as close in as the rounds have already brought them.
    float fromPlayer = DPLC:DistantFX.HeadingOf(ctl, ctl.PTickX - afState[0], ctl.PTickY - afState[1])
    float[] sceneNow = DPLC:Plugin.BattleScene(aiBattle)
    float ourSide = fromPlayer
    float progress = 0.0
    if sceneNow.Length >= 5
        if sceneNow[0] >= 0.0
            ourSide = sceneNow[0]
        endif
        progress = sceneNow[1]
    endif
    float near = 1.0 - 0.55 * progress  ; spawn distances shrink as the fight has gone on
    ctl.PBattle3DOurSide = ourSide
    float flankSide = ourSide + 90.0
    if Utility.RandomInt(0, 1) == 1
        flankSide = ourSide - 90.0
    endif
    if sceneNow.Length >= 5
        DPLC:Plugin.NoteDiagnostic("Battle #" + aiBattle + " 3D scene: our side " + (ourSide as int) + " (player from " + (fromPlayer as int) + "), " + ((progress * 100.0) as int) + "% fought, " + (sceneNow[4] as int) + " rounds, dead ours " + (sceneNow[2] as int) + " theirs " + (sceneNow[3] as int))
    endif

    ; Theirs at the target; a ready enemy facing a flank keeps a guard on that side.
    if ctl.PBattle3DPlan == ctl.PLAN_FLANK && ctl.PBattle3DReady && theirCount >= 3
        int guard = theirCount / 3
        ctl.PEnemy3D = DPLC:MoraleAndCrowd.SpawnGroup(ctl, ctl.PBattle3DMarker, ctl.PBattle3DFaction, theirCount - guard, 360.0, 300.0, 1200.0, None)
        Actor[] side = DPLC:MoraleAndCrowd.SpawnGroup(ctl, ctl.PBattle3DMarker, ctl.PBattle3DFaction, guard, flankSide, 1200.0, 1800.0, None, theirCount - guard)
        int g = 0
        while g < side.Length
            ctl.PEnemy3D.Add(side[g])
            g += 1
        endwhile
    else
        ctl.PEnemy3D = DPLC:MoraleAndCrowd.SpawnGroup(ctl, ctl.PBattle3DMarker, ctl.PBattle3DFaction, theirCount, 360.0, 300.0, 1200.0, None)
    endif
    if (ctl.PBattle3DFaction == "institute" || ctl.PBattle3DFaction == "synths") && !DPLC:Plugin.FactionDestroyed(ctl.PBattle3DFaction)
        DPLC:SettlementWar.TriggerRelayFX(ctl.PEnemy3D)
    endif

    ; Ours: the column the player saw marching in joins the main group first (no swap
    ; in front of him); the rest are placed by the plan.
    ctl.POur3D = new Actor[0]
    int k = 0
    while ctl.PHandOver && k < ctl.PHandOver.Length
        Actor walker = ctl.PHandOver[k]
        if walker && !walker.IsDead() && ctl.POur3D.Length < ourCount
            ctl.POur3D.Add(walker)
        elseif walker
            Linger(ctl, walker)
        endif
        k += 1
    endwhile
    ctl.PHandOver = new Actor[0]
    int held = 0
    if ctl.PBattle3DPlan == ctl.PLAN_FLANK || ctl.PBattle3DPlan == ctl.PLAN_FEINT
        held = ourCount / 2
    endif
    int front = ourCount - held - ctl.POur3D.Length
    if ctl.PBattle3DPlan == ctl.PLAN_ENCIRCLE
        AddAll(ctl, ctl.POur3D, SpawnOurs(ctl, front, 0.0, 180.0, 1800.0 * near, 2400.0 * near))
    elseif ctl.PBattle3DPlan == ctl.PLAN_SIEGE
        AddAll(ctl, ctl.POur3D, SpawnOurs(ctl, front, 0.0, 180.0, 3000.0 * near, 3600.0 * near))
    elseif ctl.PBattle3DPlan == ctl.PLAN_AMBUSH
        AddAll(ctl, ctl.POur3D, SpawnOurs(ctl, front, ourSide, 40.0, 900.0, 1400.0))
    elseif ctl.PBattle3DPlan == ctl.PLAN_NIGHT
        AddAll(ctl, ctl.POur3D, SpawnOurs(ctl, front, ourSide, 30.0, 1200.0 * near, 1600.0 * near))
    else
        AddAll(ctl, ctl.POur3D, SpawnOurs(ctl, front, ourSide, 25.0, 1800.0 * near, 2500.0 * near))
    endif
    if ctl.PBattle3DPlan == ctl.PLAN_FLANK
        ctl.PReserve3D = SpawnOurs(ctl, held, flankSide, 20.0, 2200.0 * near, 2800.0 * near)
    elseif ctl.PBattle3DPlan == ctl.PLAN_FEINT
        ctl.PReserve3D = SpawnOurs(ctl, held, ourSide, 20.0, 2800.0, 3300.0)
    endif
    if sceneNow.Length >= 5 && progress >= 0.1
        LayFallen(ctl, ourSide, sceneNow[2], sceneNow[3], 1800.0 * near)
    endif
    DPLC:AmbientWorld3D.AssignNamedSoldiers(ctl.POur3D, DPLC:Plugin.BattleZone(aiBattle), DPLC:Plugin.BattlePlace(aiBattle), aiBattle, 3)

    ; How each side defends (2026-11-22): the share of its men down before it breaks; their
    ; ambush when we attack: a third of them were waiting at our flank; their sally: they
    ; come at us whatever our plan.
    float[] def = DPLC:Plugin.BattleDefense(aiBattle)
    ctl.PBattle3DTheirBreak = 0.5
    ctl.PBattle3DOurBreak = 0.5
    bool theyAmbush = false
    bool theySally = false
    if def.Length >= 5
        ctl.PBattle3DTheirBreak = def[3]
        ctl.PBattle3DOurBreak = def[4]
        theyAmbush = def[0] < 0.5 && (def[2] as int) == 2
        theySally = def[0] < 0.5 && (def[2] as int) == 4
    endif
    if theyAmbush && ctl.PEnemy3D.Length >= 3
        float side = fromPlayer + 90.0
        if Utility.RandomInt(0, 1) == 1
            side = fromPlayer - 90.0
        endif
        int a = 0
        int waiting = ctl.PEnemy3D.Length / 3
        while a < waiting
            Actor lying = ctl.PEnemy3D[a]
            if lying && !lying.IsDead()
                float dist = Utility.RandomFloat(900.0, 1400.0)
                float spread = side + Utility.RandomFloat(-20.0, 20.0)
                lying.MoveTo(akPlayer, dist * Math.Sin(spread), dist * Math.Cos(spread), 0.0)
                DPLC:Ground.Settle(lying)
            endif
            a += 1
        endwhile
        Debug.Notification("Battle #" + aiBattle + ": they were waiting for us! Fire from the " + CompassWord(ctl, side) + ".")
    endif

    ; Who opens fire.
    bool enemyAware = true
    bool oursAttack = true
    if ctl.PBattle3DPlan == ctl.PLAN_AMBUSH
        enemyAware = ctl.PBattle3DReady  ; read: they go for our hidden men at once
        oursAttack = ctl.PBattle3DReady
    elseif ctl.PBattle3DPlan == ctl.PLAN_NIGHT
        enemyAware = ctl.PBattle3DReady  ; an alert camp
    elseif ctl.PBattle3DPlan == ctl.PLAN_SIEGE
        enemyAware = false
        oursAttack = false
    elseif ctl.PBattle3DPlan == ctl.PLAN_BARRAGE
        ; The guns first (the sim only keeps Barrage when guns are in range): our men
        ; wait while the shells fall, then go in (RunPlan3D).
        oursAttack = false
        ctl.PBarrageSet = false  ; the smoke round marks the target on the first tick
        ctl.PBattle3DShells = 2 + (info[3] as int)
        if ctl.PBattle3DShells > 6
            ctl.PBattle3DShells = 6
        endif
    endif
    if theyAmbush || theySally
        enemyAware = true  ; they open the fight
    endif
    if oursAttack
        StartFighting(ctl, ctl.POur3D, ctl.PEnemy3D)
        if ctl.PYardVanilla && ctl.PYardVanilla.Length > 0
            StartFighting(ctl, ctl.POur3D, ctl.PYardVanilla)
        endif
    endif
    if enemyAware
        StartFighting(ctl, ctl.PEnemy3D, ctl.POur3D)
        if ctl.PYardVanilla && ctl.PYardVanilla.Length > 0
            StartFighting(ctl, ctl.PYardVanilla, ctl.POur3D)
        endif
    endif
    Debug.Notification("Battle #" + aiBattle + ": " + PlanOpening(ctl, ctl.PBattle3DPlan, ctl.PBattle3DReady, flankSide))
    DPLC:Commander3D.BringIn(ctl, aiBattle)  ; the field commander in person, when it is safe
    DPLC:Agents.AgentInBattle(ctl, aiBattle, afState[2] as int)  ; our agent there turns on them, or stays out of it
EndFunction

string Function PlanOpening(DPLC:Controller ctl, int aiPlan, bool abReady, float afFlankSide) global
    if aiPlan == ctl.PLAN_FLANK
        if abReady
            return "they guard their flank. The flank group goes in anyway."
        endif
        return "hold their eyes. The flank group comes in from the " + CompassWord(ctl, afFlankSide) + "."
    elseif aiPlan == ctl.PLAN_ENCIRCLE
        return "the ring is closed. None of them leaves."
    elseif aiPlan == ctl.PLAN_AMBUSH
        if abReady
            return "they saw the ambush. They come for our men!"
        endif
        return "our men lie in wait. Hold fire until they spring it."
    elseif aiPlan == ctl.PLAN_HITRUN
        return "strike hard. We pull out in a minute."
    elseif aiPlan == ctl.PLAN_FEINT
        return "the first line falls back soon. Draw them in."
    elseif aiPlan == ctl.PLAN_NIGHT
        if abReady
            return "their camp is awake. No surprise tonight."
        endif
        return "they have not seen us. First shot is ours."
    elseif aiPlan == ctl.PLAN_SIEGE
        return "our lines hold around them. Watch for a breakout."
    elseif aiPlan == ctl.PLAN_BARRAGE
        return "the guns fire first. Keep clear of the target!"
    endif
    return "you are here. Lead them!"
EndFunction

string Function CompassWord(DPLC:Controller ctl, float afHeading) global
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

bool Function IsNight(DPLC:Controller ctl, float afHoursAhead = 0.0) global
    float day = Utility.GetCurrentGameTime() + afHoursAhead / 24.0
    float hour = (day - Math.Floor(day)) * 24.0
    return hour >= 20.0 || hour < 6.0
EndFunction

Actor[] Function SpawnOurs(DPLC:Controller ctl, int aiCount, float afSide, float afSpread, float afMin, float afMax) global
    Actor[] out = new Actor[0]
    Actor[] anchors = new Actor[0]
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    float cx = ctl.PBattle3DMarker.GetPositionX()
    float cy = ctl.PBattle3DMarker.GetPositionY()
    float cz = ctl.PBattle3DMarker.GetPositionZ()
    bool allRound = afSpread >= 180.0
    float[] cover = new float[0]
    float[] roofs = new float[0]
    int roofStride = 3
    int totalRoofs = 0
    int roofSlots = 0
    if aiCount > 0
        float midDist = (afMin + afMax) * 0.5
        float sx = cx
        float sy = cy
        if !allRound
            sx = cx + midDist * Math.Sin(afSide)
            sy = cy + midDist * Math.Cos(afSide)
        endif
        cover = DPLC:Plugin.TacticalCoverSpots(sx, sy, cz, afSide + 180.0, aiCount, 900.0)
    endif
    if aiCount >= 4 && !allRound
        roofs = DPLC:Plugin.RooftopWatchSpots(cx, cy, cz, afSide, 2, 1800.0)
        if roofs && roofs.Length >= 3
            if roofs.Length % 3 != 0 && roofs.Length % 4 == 0
                roofStride = 4
            endif
            totalRoofs = roofs.Length / roofStride
            int maxMarksmen = 1
            if aiCount >= 5
                maxMarksmen = 2
            endif
            roofSlots = totalRoofs
            if roofSlots > maxMarksmen
                roofSlots = maxMarksmen
            endif
        endif
    endif
    if !soldier || aiCount <= 0
        return out
    endif
    ; Where each man stands is worked out first, then all are placed in two DLL calls (one
    ; by one, a man waited five frames or more: 4 s for a battle): marksmen on roofs they see
    ; the target from and men at cover spots read from the navmesh stand exactly there; the
    ; rest on clear dry ground round their side (world.bin, so not in a building or over the
    ; water: seen 2026-11-11 at the USS Riptide), on the real ground.
    float[] exact = new float[0]
    int roofStart = aiCount - roofSlots
    int nextRoof = 0
    int loose = 0
    int k = 0
    while k < aiCount
        bool onRoof = false
        if roofSlots > 0 && k >= roofStart
            while !onRoof && nextRoof < totalRoofs
                int ri = nextRoof * roofStride
                nextRoof += 1
                if ri + 2 < roofs.Length
                    float rx = roofs[ri]
                    float ry = roofs[ri + 1]
                    float rz = roofs[ri + 2]
                    if DPLC:Plugin.HasLineOfSight3D(rx, ry, rz + 64.0, cx, cy, cz + 64.0)
                        DPLC:Ground.AddSpot(exact, rx, ry, rz, DPLC:DistantFX.HeadingOf(ctl, cx - rx, cy - ry))
                        onRoof = true
                    endif
                endif
            endwhile
        endif
        int ci = k * 3
        if !onRoof
            if cover != None && ci + 2 < cover.Length
                DPLC:Ground.AddSpot(exact, cover[ci], cover[ci + 1], cover[ci + 2], DPLC:DistantFX.HeadingOf(ctl, cx - cover[ci], cy - cover[ci + 1]))
            else
                loose += 1
            endif
        endif
        k += 1
    endwhile
    float[] open = new float[0]
    if loose > 0
        float side = afSide
        if allRound
            side = 360.0  ; SpawnSpots: all round
        endif
        float[] offs = DPLC:Plugin.SpawnSpots(ctl.PBattle3DMarker, loose, side, afMin, afMax)
        int j = 0
        while j < loose
            float dx = 0.0
            float dy = 0.0
            if j * 2 + 1 < offs.Length
                dx = offs[j * 2]
                dy = offs[j * 2 + 1]
            else
                float angle = afSide + Utility.RandomFloat(-afSpread, afSpread)
                if allRound  ; evenly spaced (seen 2026-11-12 at Mass Bay with gaps)
                    angle = afSide + j * (360.0 / loose) + Utility.RandomFloat(-10.0, 10.0)
                endif
                float dist = Utility.RandomFloat(afMin, afMax)
                dx = dist * Math.Sin(angle)
                dy = dist * Math.Cos(angle)
            endif
            DPLC:Ground.AddSpot(open, cx + dx, cy + dy, cz, DPLC:DistantFX.HeadingOf(ctl, -dx, -dy))
            j += 1
        endwhile
    endif
    ; never in front of his face: a spot near the player goes out to SPAWN_CLEAR from him
    ; (then set on the ground like the loose ones)
    float[] keep = new float[0]
    ClearOfPlayer(ctl, exact, keep, open)
    AddAll(ctl, out, DPLC:Ground.SpawnMen(soldier, keep, ctl.PBattle3DMarker, false))
    AddAll(ctl, out, DPLC:Ground.SpawnMen(soldier, open, ctl.PBattle3DMarker, true))
    return out
EndFunction

; afExact spots (x, y, z, heading) far enough from the player go to afKeep; the others are
; pushed out to SPAWN_CLEAR from him, away from him, and go to afOpen (set on the ground).
; afOpen's own spots are pushed out in place.
Function ClearOfPlayer(DPLC:Controller ctl, float[] afExact, float[] afKeep, float[] afOpen) global
    float px = ctl.PTickX
    float py = ctl.PTickY
    float clear = ctl.SPAWN_CLEAR
    int k = 0
    while k + 3 < afExact.Length
        float dx = afExact[k] - px
        float dy = afExact[k + 1] - py
        float d = Math.Sqrt(dx * dx + dy * dy)
        if d >= clear
            DPLC:Ground.AddSpot(afKeep, afExact[k], afExact[k + 1], afExact[k + 2], afExact[k + 3])
        else
            if d < 1.0
                dx = 0.0
                dy = 1.0
                d = 1.0
            endif
            DPLC:Ground.AddSpot(afOpen, px + dx / d * clear, py + dy / d * clear, afExact[k + 2], afExact[k + 3])
        endif
        k += 4
    endwhile
    k = 0
    while k + 3 < afOpen.Length
        float ox = afOpen[k] - px
        float oy = afOpen[k + 1] - py
        float od = Math.Sqrt(ox * ox + oy * oy)
        if od < clear
            if od < 1.0
                ox = 0.0
                oy = 1.0
                od = 1.0
            endif
            afOpen[k] = px + ox / od * clear
            afOpen[k + 1] = py + oy / od * clear
        endif
        k += 4
    endwhile
EndFunction

; The fallen of the rounds before he came (some of each side, not all), lying between our
; line and theirs. Bodies go with the battle's other dead (deleted when he has left).
Function LayFallen(DPLC:Controller ctl, float afOurSide, float afOursLost, float afTheirsLost, float afOurLine) global
    int ours = Math.Floor(afOursLost + 0.5)
    int theirs = Math.Floor(afTheirsLost + 0.5)
    if ours > ctl.FALLEN_MAX
        ours = ctl.FALLEN_MAX
    endif
    if theirs > ctl.FALLEN_MAX
        theirs = ctl.FALLEN_MAX
    endif
    if ours + theirs <= 0
        return
    endif
    float[] spots = new float[0]
    float cx = ctl.PBattle3DMarker.GetPositionX()
    float cy = ctl.PBattle3DMarker.GetPositionY()
    float cz = ctl.PBattle3DMarker.GetPositionZ()
    int k = 0
    while k < ours  ; ours fell going in: on our side, short of the target
        float a = afOurSide + Utility.RandomFloat(-30.0, 30.0)
        float d = afOurLine * Utility.RandomFloat(0.45, 0.85)
        DPLC:Ground.AddSpot(spots, cx + d * Math.Sin(a), cy + d * Math.Cos(a), cz, Utility.RandomFloat(0.0, 360.0))
        k += 1
    endwhile
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    Actor[] fallen = DPLC:Ground.SpawnMen(soldier, spots, ctl.PBattle3DMarker, true)
    float[] theirSpots = new float[0]
    k = 0
    while k < theirs  ; theirs fell holding: near the target, facing us
        float ta = afOurSide + Utility.RandomFloat(-50.0, 50.0)
        float td = afOurLine * Utility.RandomFloat(0.1, 0.4)
        DPLC:Ground.AddSpot(theirSpots, cx + td * Math.Sin(ta), cy + td * Math.Cos(ta), cz, Utility.RandomFloat(0.0, 360.0))
        k += 1
    endwhile
    AddAll(ctl, fallen, DPLC:Ground.SpawnMen(DPLC:MoraleAndCrowd.EnemyBase(ctl, ctl.PBattle3DFaction), theirSpots, ctl.PBattle3DMarker, true))
    int laid = 0
    k = 0
    while k < fallen.Length
        if fallen[k]
            fallen[k].Kill()
            if !ctl.PDead3D
                ctl.PDead3D = new Actor[0]
            endif
            ctl.PDead3D.Add(fallen[k])
            laid += 1
        endif
        k += 1
    endwhile
    DPLC:Plugin.NoteDiagnostic("Battle #" + ctl.PBattle3DId + " 3D: " + laid + " fallen laid (" + ours + " ours, " + theirs + " theirs)")
EndFunction

Function AddAll(DPLC:Controller ctl, Actor[] akInto, Actor[] akFrom) global
    int k = 0
    while k < akFrom.Length
        akInto.Add(akFrom[k])
        k += 1
    endwhile
EndFunction

Function CloseIn(DPLC:Controller ctl, Actor[] akGroup) global
    if !ctl.PBattle3DMarker
        return
    endif
    Var[] args = new Var[2]
    args[0] = ctl.PBattle3DMarker
    args[1] = 1.0
    int[] loafers = DPLC:Plugin.GroupIdleFar(akGroup, ctl.PBattle3DMarker, 1000.0)  ; one call, not three a man
    int k = 0
    while k < loafers.Length
        akGroup[loafers[k]].CallFunctionNoWait("PathToReference", args)
        k += 1
    endwhile
EndFunction

Function StartFighting(DPLC:Controller ctl, Actor[] akWho, Actor[] akAgainst) global
    if akAgainst.Length == 0
        return
    endif
    ; everyone asked in one DLL call (four or five calls a man before, at every battle's start)
    int[] st = DPLC:Plugin.FightersState(akWho, akAgainst)
    ActorValue temper = None
    int k = 0
    while k < akWho.Length && k < st.Length
        int s = st[k]
        if s > 0
            Actor a = akWho[k]
            DPLC:MoraleAndCrowd.StopRunning(ctl, a)
            if Math.LogicalAnd(s, 2) != 0
                if !temper
                    temper = Game.GetAggressionAV()
                endif
                a.SetValue(temper, 1.0)  ; back from a feigned or ordered fall-back
                if Math.LogicalAnd(s, 4) != 0
                    a.SetValue(Game.GetConfidenceAV(), 3.0)  ; brave again
                endif
            endif
            if Math.LogicalAnd(s, 8) != 0
                a.StartCombat(akAgainst[k % akAgainst.Length])
            endif
        endif
        k += 1
    endwhile
EndFunction

bool Function RunPlan3D(DPLC:Controller ctl, Actor akPlayer) global
    float since = Utility.GetCurrentRealTime() - ctl.PBattle3DStartTime
    if since < 0.0
        since = 1000.0
    endif
    ; Seen 2026-11-13 (Back Street Apparel): three raiders all died between two ticks
    ; (5 s), so the pull-out never came; the battle counted as won and our men went on
    ; killing the game's own raiders. A hit and run now pulls out even then.
    bool hitRunDone = ctl.PBattle3DPlan == ctl.PLAN_HITRUN && ctl.PBattle3DPhase == 0 && (since > ctl.HITRUN_TIME || DPLC:MoraleAndCrowd.DeadIn(ctl, ctl.PEnemy3D) * 3 >= ctl.PEnemy3D.Length)
    if !hitRunDone && ctl.PEnemy3D.Length > 0 && DPLC:MoraleAndCrowd.AliveIn(ctl, ctl.PEnemy3D) == 0
        return false  ; seen 2026-11-12: a feint fell back after the ghouls were all dead
    endif
    if ctl.PBattle3DPlan == ctl.PLAN_BARRAGE && ctl.PBattle3DPhase == 0
        ; As the game's own artillery smoke grenade (2026-11-22: shells used to land on each
        ; of them, too strong): a smoke round marks the middle of their group, the guns at
        ; our battery fire, and after the flight the shells fall scattered round the smoke
        ; (wider with no spotter near: a post of ours or Railroad intel), one a tick. Real
        ; explosions: our men wait clear until the guns stop, then go in.
        if ctl.PBattle3DShells > 0
            if !ctl.PBarrageSet
                float sx = 0.0
                float sy = 0.0
                float sz = 0.0
                int alive = 0
                int k = 0
                while k < ctl.PEnemy3D.Length
                    Actor e = ctl.PEnemy3D[k]
                    if e && !e.IsDead()
                        sx += e.GetPositionX()
                        sy += e.GetPositionY()
                        sz += e.GetPositionZ()
                        alive += 1
                    endif
                    k += 1
                endwhile
                if alive > 0
                    ctl.PBarrageX = sx / alive
                    ctl.PBarrageY = sy / alive
                    ctl.PBarrageZ = sz / alive
                    ctl.PBarrageSet = true
                    ctl.PBarrageLandAt = since + 5.0  ; the shells' flight
                    string[] from = DPLC:Plugin.BarrageFrom(ctl.PBattle3DId)
                    ctl.PBarrageSpread = 1100.0
                    string battery = "the Castle"
                    if from.Length >= 2
                        battery = from[0]
                        if from[1] == "1"
                            ctl.PBarrageSpread = 600.0
                        endif
                    endif
                    ctl.PDistantCursor = DPLC:WorldData.SetMarker(ctl, ctl.PDistantCursor)
                    if ctl.PDistantCursor && ctl.RedFlareExplosion
                        ctl.PDistantCursor.SetPosition(ctl.PBarrageX, ctl.PBarrageY, ctl.PBarrageZ)
                        DPLC:Ground.Settle(ctl.PDistantCursor)
                        ctl.PDistantCursor.PlaceAtMe(ctl.RedFlareExplosion)  ; the smoke round on the target
                    endif
                    string aimed = "spotted"
                    if ctl.PBarrageSpread > 700.0
                        aimed = "no spotter: they fall wide"
                    endif
                    Debug.Notification("Smoke on the target. The guns at " + battery + " fire (" + aimed + "). Keep clear!")
                endif
            elseif since >= ctl.PBarrageLandAt
                ctl.PDistantCursor = DPLC:WorldData.SetMarker(ctl, ctl.PDistantCursor)
                if ctl.PDistantCursor
                    float r = ctl.PBarrageSpread * Math.Sqrt(Utility.RandomFloat(0.0, 1.0))
                    float a = Utility.RandomFloat(0.0, 360.0)
                    float tx = ctl.PBarrageX + r * Math.Sin(a)
                    float ty = ctl.PBarrageY + r * Math.Cos(a)
                    ctl.PDistantCursor.SetPosition(tx, ty, ctl.PBarrageZ)
                    DPLC:Ground.Settle(ctl.PDistantCursor)
                    tx = ctl.PDistantCursor.GetPositionX()
                    ty = ctl.PDistantCursor.GetPositionY()
                    float tz = ctl.PDistantCursor.GetPositionZ()
                    if !DPLC:Plugin.PlaySound3DAt(0x000629DD, tx, ty, tz + 300.0, 0, 0)
                        Sound whistle = Game.GetFormFromFile(0x000629DD, "Fallout4.esm") as Sound  ; FXProjectileArtilleryMinutemen
                        if whistle
                            whistle.Play(ctl.PDistantCursor)
                        endif
                    endif
                    bool fired = false
                    float[] arc = DPLC:Plugin.ArtillerySkyArc(ctl.PBattle3DId, tx, ty, tz)
                    Weapon artyWep = Game.GetFormFromFile(0x0005DE31, "Fallout4.esm") as Weapon  ; WorkshopArtilleryWeapon
                    Ammo artyAmmo = Game.GetFormFromFile(0x0005DE33, "Fallout4.esm") as Ammo
                    if arc && arc.Length >= 6 && artyWep && artyAmmo
                        ctl.PArtillerySkyMarker = DPLC:WorldData.SetMarker(ctl, ctl.PArtillerySkyMarker)
                        if ctl.PArtillerySkyMarker
                            ctl.PArtillerySkyMarker.SetPosition(arc[0], arc[1], arc[2])
                            DPLC:Plugin.PlaceRefTransform(ctl.PArtillerySkyMarker, arc[0], arc[1], arc[2], arc[3], arc[4], arc[5])
                            artyWep.Fire(ctl.PArtillerySkyMarker, artyAmmo)
                            fired = true
                        endif
                    endif
                    if fired
                        DPLC:Plugin.PlayDelayedArtilleryBoom(tx, ty, tz, DPLC:WorldData.PlayerDist(ctl, tx, ty))
                    else
                        Form shell = Game.GetFormFromFile(0x000AE812, "Fallout4.esm")  ; MinArtilleryExplosion fallback
                        if shell
                            ctl.PDistantCursor.PlaceAtMe(shell)
                        endif
                    endif
                endif
                ctl.PBattle3DShells -= 1
            endif
        else
            ctl.PBarrageSet = false
            ctl.PBattle3DPhase = 1
            StartFighting(ctl, ctl.POur3D, ctl.PEnemy3D)
            StartFighting(ctl, ctl.PEnemy3D, ctl.POur3D)
            Debug.Notification("The guns fall silent. Go!")
        endif
    elseif ctl.PBattle3DPlan == ctl.PLAN_FLANK && ctl.PBattle3DPhase == 0 && since > ctl.FLANK_DELAY
        ctl.PBattle3DPhase = 1
        StartFighting(ctl, ctl.PReserve3D, ctl.PEnemy3D)
        AddAll(ctl, ctl.POur3D, ctl.PReserve3D)
        ctl.PReserve3D = new Actor[0]
        Debug.Notification("The flank group hits them!")
    elseif ctl.PBattle3DPlan == ctl.PLAN_AMBUSH && ctl.PBattle3DPhase == 0
        bool sprung = since > ctl.AMBUSH_SPRING || ctl.PBattle3DReady
        int k = 0
        while !sprung && k < ctl.PEnemy3D.Length
            sprung = ctl.PEnemy3D[k] && (ctl.PEnemy3D[k].IsInCombat() || ctl.PEnemy3D[k].IsDead())
            k += 1
        endwhile
        if sprung
            ctl.PBattle3DPhase = 1
            StartFighting(ctl, ctl.POur3D, ctl.PEnemy3D)
            StartFighting(ctl, ctl.PEnemy3D, ctl.POur3D)
            if !ctl.PBattle3DReady
                Debug.Notification("The ambush springs!")
            endif
        endif
    elseif hitRunDone
        ; Seen in game 2026-11-08: Hit and Run fought to the last man. Now it pulls out.
        ctl.PBattle3DPhase = 1
        float oursLost = ctl.PBattle3DOurs * (DPLC:MoraleAndCrowd.DeadIn(ctl, ctl.POur3D) as float / ctl.POur3D.Length as float)
        float enemyLost = ctl.PBattle3DEnemy * (DPLC:MoraleAndCrowd.DeadIn(ctl, ctl.PEnemy3D) as float / ctl.PEnemy3D.Length as float)
        FallBack(ctl, ctl.POur3D, ctl.PBattle3DOurSide, 4500.0)
        int result = 0  ; the rounds finish it
        if enemyLost > oursLost
            result = 1  ; the raid did its job
        endif
        Debug.Notification("Hit and run: our men pull out.")
        DPLC:Plugin.ResolveBattle3D(ctl.PBattle3DId, oursLost - ctl.PBattle3DOursShown, enemyLost - ctl.PBattle3DEnemyShown, result)
        EndBattle3D(ctl)
        return true
    elseif ctl.PBattle3DPlan == ctl.PLAN_FEINT && ctl.PBattle3DPhase == 0 && since > ctl.FEINT_BACK
        ctl.PBattle3DPhase = 1
        ; Seen in game 2026-11-14: they ran a few steps and went back in. The fall-back
        ; point was 2600 out, about where they had started (1800-2500): it is now well
        ; behind the second line (2800-3300), so the chasers run into it.
        FallBack(ctl, ctl.POur3D, ctl.PBattle3DOurSide, ctl.FEINT_RUN)
        DPLC:Plugin.NoteDiagnostic("Battle #" + ctl.PBattle3DId + " 3D: feint falls back, " + ctl.POur3D.Length + " men, " + ctl.PReserve3D.Length + " held back, they were ready: " + ctl.PBattle3DReady)
        if ctl.PBattle3DReady
            StopFighting(ctl, ctl.PEnemy3D)
            Debug.Notification("We fall back. They do not take the bait.")
        else
            Debug.Notification("We fall back. They give chase!")
        endif
    elseif ctl.PBattle3DPlan == ctl.PLAN_FEINT && ctl.PBattle3DPhase == 1
        KeepFallingBack(ctl, ctl.POur3D)
        bool turn = since > ctl.FEINT_BACK + ctl.FEINT_TURN
        if !turn && !ctl.PBattle3DReady && ctl.PReserve3D.Length > 0 && ctl.PReserve3D[0]
            int k = 0
            while !turn && k < ctl.PEnemy3D.Length
                turn = ctl.PEnemy3D[k] && !ctl.PEnemy3D[k].IsDead() && ctl.PEnemy3D[k].GetDistance(ctl.PReserve3D[0]) < 1500.0
                k += 1
            endwhile
        endif
        if turn
            DPLC:Plugin.NoteDiagnostic("Battle #" + ctl.PBattle3DId + " 3D: feint turns on them")
            ctl.PBattle3DPhase = 2
            AddAll(ctl, ctl.POur3D, ctl.PReserve3D)
            ctl.PReserve3D = new Actor[0]
            StartFighting(ctl, ctl.POur3D, ctl.PEnemy3D)
            StartFighting(ctl, ctl.PEnemy3D, ctl.POur3D)
            Debug.Notification("Now! We turn on them!")
        endif
    elseif ctl.PBattle3DPlan == ctl.PLAN_SIEGE && Utility.GetCurrentRealTime() - ctl.PBattle3DLastSally > ctl.SIEGE_SALLY
        ; A breakout: a third of the living try our lines.
        ctl.PBattle3DLastSally = Utility.GetCurrentRealTime()
        Actor[] sally = new Actor[0]
        int k = 0
        while k < ctl.PEnemy3D.Length && sally.Length * 3 < ctl.PEnemy3D.Length
            if ctl.PEnemy3D[k] && !ctl.PEnemy3D[k].IsDead() && !ctl.PEnemy3D[k].IsInCombat()
                sally.Add(ctl.PEnemy3D[k])
            endif
            k += 1
        endwhile
        if sally.Length > 0
            StartFighting(ctl, sally, ctl.POur3D)
            StartFighting(ctl, ctl.POur3D, sally)
            Debug.Notification("They try to break out!")
        endif
    endif
    return false
EndFunction

Function FallBack(DPLC:Controller ctl, Actor[] akGroup, float afSide, float afDistance) global
    ObjectReference goal = DPLC:WorldData.SetMarker(ctl, None)
    if goal && ctl.PBattle3DMarker
        goal.SetPosition(ctl.PBattle3DMarker.GetPositionX() + afDistance * Math.Sin(afSide), ctl.PBattle3DMarker.GetPositionY() + afDistance * Math.Cos(afSide), ctl.PBattle3DMarker.GetPositionZ())
        DPLC:Ground.Settle(goal)
    endif
    ctl.PFallBackGoal = goal
    WalkBack(ctl, akGroup)
    if goal
        if !ctl.PFallBackGoals
            ctl.PFallBackGoals = new ObjectReference[0]
        endif
        ctl.PFallBackGoals.Add(goal)
    endif
EndFunction

Function WalkBack(DPLC:Controller ctl, Actor[] akGroup) global
    Var[] args = new Var[2]
    args[0] = ctl.PFallBackGoal
    args[1] = 1.0
    int k = 0
    while k < akGroup.Length
        Actor a = akGroup[k]
        if a && !DPLC:MoraleAndCrowd.RunOff(ctl, a, ctl.PFallBackGoal, ctl.FLEE_SPEED, true) && !a.IsDead()
            a.SetValue(Game.GetAggressionAV(), 0.0)
            a.SetValue(Game.GetConfidenceAV(), 0.0)
            a.StopCombat()
            if ctl.PFallBackGoal
                a.CallFunctionNoWait("PathToReference", args)
            endif
        endif
        k += 1
    endwhile
EndFunction

Function Withdraw(DPLC:Controller ctl, Actor[] akGroup, float afSide, float afDistance) global
    ctl.PWithdrawGoal = DPLC:WorldData.SetMarker(ctl, ctl.PWithdrawGoal)
    if !ctl.PWithdrawGoal || !ctl.PBattle3DMarker
        return
    endif
    ctl.PWithdrawGoal.SetPosition(ctl.PBattle3DMarker.GetPositionX() + afDistance * Math.Sin(afSide), ctl.PBattle3DMarker.GetPositionY() + afDistance * Math.Cos(afSide), ctl.PBattle3DMarker.GetPositionZ())
    DPLC:Ground.Settle(ctl.PWithdrawGoal)
    ctl.PWithdrawSince = Utility.GetCurrentRealTime()
    ctl.PWithdrawTicks = 0
    ctl.PWithdrawing = new Actor[0]
    ctl.PWithdrawDone = new Actor[0]
    Var[] args = new Var[2]
    args[0] = ctl.PWithdrawGoal
    args[1] = 1.0
    int k = 0
    while k < akGroup.Length
        Actor a = akGroup[k]
        if a
            if !DPLC:MoraleAndCrowd.RunOff(ctl, a, ctl.PWithdrawGoal, ctl.WITHDRAW_SPEED, false)
                a.CallFunctionNoWait("PathToReference", args)  ; without CK part Q
            endif
            ctl.PWithdrawing.Add(a)
        endif
        k += 1
    endwhile
EndFunction

Function KeepWithdrawing(DPLC:Controller ctl) global
    if !ctl.PWithdrawing || ctl.PWithdrawing.Length == 0
        return
    endif
    int k = ctl.PWithdrawing.Length
    if !ctl.PWithdrawGoal || Utility.GetCurrentRealTime() - ctl.PWithdrawSince > ctl.WITHDRAW_MAX
        if ctl.PWithdrawGoal
            int rem = 0
            while rem < ctl.PWithdrawing.Length
                Actor ra = ctl.PWithdrawing[rem]
                if ra && !ra.IsDead() && !ra.IsDisabled()
                    DPLC:MoraleAndCrowd.RunOff(ctl, ra, ctl.PWithdrawGoal, ctl.WITHDRAW_SPEED, false)
                endif
                rem += 1
            endwhile
        endif
        ctl.PWithdrawing = new Actor[0]  ; those still short of it run on (the package holds them)
        return
    endif
    while k > 0
        k -= 1
        if !ctl.PWithdrawing[k] || (ctl.PWithdrawDone && ctl.PWithdrawDone.Find(ctl.PWithdrawing[k]) >= 0)
            ctl.PWithdrawing.Remove(k)
        endif
    endwhile
    ctl.PWithdrawDone = new Actor[0]
    ctl.PWithdrawTicks += 1
    ; Leapfrog ordered retreat by bounds: half bounds back while the other half pauses to
    ; provide covering fire when enemies are still alive nearby (groups of 2 or fewer fall back together).
    bool hasFoes = false
    if ctl.PWithdrawing.Length > 2
        if ctl.PBattle3DMarker && DPLC:Plugin.HasHostilesNear(ctl.PBattle3DMarker, 4500.0)
            hasFoes = true
        elseif ctl.PWithdrawing[0] && DPLC:Plugin.HasHostilesNear(ctl.PWithdrawing[0], 3000.0)
            hasFoes = true
        endif
    endif
    bool useBounds = hasFoes && ctl.PWithdrawing.Length > 2
    int coverParity = ctl.PWithdrawTicks % 2
    k = 0
    while k < ctl.PWithdrawing.Length
        bool fire = useBounds && (k % 2 == coverParity)
        Var[] args = new Var[2]  ; one each: the thread reads it later
        args[0] = ctl.PWithdrawing[k]
        args[1] = fire
        ctl.CallFunctionNoWait("WithdrawStep", args)
        k += 1
    endwhile
EndFunction

Function WithdrawStep(DPLC:Controller ctl, Actor akWho, bool abFire) global
    ; Seen in game 2026-11-14: let go at the fall-back point, they went back into the
    ; fight and back again. Once within 600u of the rally point they stay on the running
    ; package there (holding them out of the fight) until out of sight (Linger).
    if !akWho || akWho.IsDead() || akWho.IsDisabled() || akWho.GetDistance(ctl.PWithdrawGoal) < 600.0
        if akWho && !akWho.IsDead() && !akWho.IsDisabled() && ctl.PWithdrawGoal
            DPLC:MoraleAndCrowd.RunOff(ctl, akWho, ctl.PWithdrawGoal, ctl.WITHDRAW_SPEED, false)
        endif
        if ctl.PWithdrawDone
            ctl.PWithdrawDone.Add(akWho)
        endif
        return
    endif
    if abFire
        DPLC:MoraleAndCrowd.StopRunning(ctl, akWho)  ; pause and provide covering fire for the bounding half
    elseif !DPLC:MoraleAndCrowd.RunOff(ctl, akWho, ctl.PWithdrawGoal, ctl.WITHDRAW_SPEED, false)
        Var[] args = new Var[2]
        args[0] = ctl.PWithdrawGoal
        args[1] = 1.0
        akWho.CallFunctionNoWait("PathToReference", args)
    endif
EndFunction

Function KeepFallingBack(DPLC:Controller ctl, Actor[] akGroup) global
    Actor[] caught = new Actor[0]
    bool onPackage = DPLC:MoraleAndCrowd.FleeCrowd(ctl) != None
    int k = 0
    while k < akGroup.Length
        Actor a = akGroup[k]
        if a
            if onPackage
                caught.Add(a)  ; RunOff skips those on their way
            elseif !a.IsDead() && (a.IsInCombat() || (ctl.PFallBackGoal && a.GetDistance(ctl.PFallBackGoal) > 500.0))
                caught.Add(a)
            endif
        endif
        k += 1
    endwhile
    if caught.Length > 0
        WalkBack(ctl, caught)
    endif
EndFunction

Function StopFighting(DPLC:Controller ctl, Actor[] akGroup) global
    int k = 0
    while k < akGroup.Length
        if akGroup[k] && !akGroup[k].IsDead()
            akGroup[k].StopCombat()
        endif
        k += 1
    endwhile
EndFunction

Function ClearFallBackGoals(DPLC:Controller ctl) global
    int k = 0
    while ctl.PFallBackGoals && k < ctl.PFallBackGoals.Length
        if ctl.PFallBackGoals[k]
            ctl.PFallBackGoals[k].Delete()
        endif
        k += 1
    endwhile
    ctl.PFallBackGoals = new ObjectReference[0]
EndFunction

string Function BattlePlaceTitle(DPLC:Controller ctl, int aiBattle) global
    string place = DPLC:Plugin.BattlePlace(aiBattle)
    if place != ""
        return DPLC:Plugin.NodeName(place)
    endif
    return DPLC:Plugin.ZoneName(DPLC:Plugin.BattleZone(aiBattle))
EndFunction

; The yard is ours and some of theirs hold out inside: tell the player, mark the place on
; his map (seen 2026-11-22: a new player would never know to go in). abNow: at once (the
; yard just fell), else at most once a minute while he is near and not inside.
Function InsideCall(DPLC:Controller ctl, int aiBattle, bool abNow) global
    float now = Utility.GetCurrentRealTime()
    if !abNow && now < ctl.PInsideCallAt
        return
    endif
    if ctl.PInsideBattle == aiBattle
        return  ; he is in there already
    endif
    ctl.PInsideCallAt = now + 60.0
    float[] s = DPLC:Plugin.BattleState(aiBattle)
    int left = 0
    if s.Length >= 8
        left = Math.Ceiling(s[7]) as int
    endif
    Debug.Notification("Battle #" + aiBattle + ": the yard is ours. " + left + " of them hold out inside " + BattlePlaceTitle(ctl, aiBattle) + ": go in, our men follow you.")
    int zone = DPLC:Plugin.BattleZone(aiBattle)
    if zone >= 0
        DPLC:HolotapeUI.ShowMarker(ctl, DPLC:HolotapeUI.PlaceOrderMarker(ctl, DPLC:HolotapeUI.ZoneTargetPoint(ctl, zone)), DPLC:HolotapeUI.ZoneNameLocation(ctl, zone))
    endif
EndFunction

Function EndBattle3D(DPLC:Controller ctl, bool abNow = false) global
    ; Keep Minutemen fighting if live hostiles still shoot at them nearby.
    bool stopOurs = abNow || !ctl.PBattle3DMarker || !DPLC:Plugin.HasHostilesNear(ctl.PBattle3DMarker, 3000.0)
    int k = 0
    while ctl.PReserve3D && k < ctl.PReserve3D.Length
        KeepOrDelete(ctl, ctl.PReserve3D[k], abNow, stopOurs)
        k += 1
    endwhile
    ctl.PReserve3D = new Actor[0]
    k = 0
    while k < ctl.POur3D.Length
        KeepOrDelete(ctl, ctl.POur3D[k], abNow, stopOurs)
        k += 1
    endwhile
    k = 0
    while k < ctl.PEnemy3D.Length
        KeepOrDelete(ctl, ctl.PEnemy3D[k], abNow, true)
        k += 1
    endwhile
    ctl.POur3D = new Actor[0]
    ctl.PEnemy3D = new Actor[0]
    ctl.PYardVanilla = new Actor[0]  ; vanilla refs: release reference without disabling or deleting
    ctl.PBattle3DId = 0
    ; Our agent who turned on them went with our men: the war brings him home now.
    if ctl.PAgentRevealed
        DPLC:Plugin.UnregisterAgent3D(ctl.PAgentRevealed)
        ctl.UnregisterForRemoteEvent(ctl.PAgentRevealed, "OnDeath")
        ctl.PAgentRevealed = None
        ctl.PAgentRevealedName = ""
    endif
EndFunction

Function KeepOrDelete(DPLC:Controller ctl, Actor akWho, bool abNow = false, bool abStopCombat = true) global
    if !akWho
        return
    endif
    DPLC:MoraleAndCrowd.Sandbox(ctl, akWho, false)  ; out of the PostGuards collection, or it stays in the save
    if akWho.IsDead()
        if !ctl.PDead3D
            ctl.PDead3D = new Actor[0]
        endif
        ctl.PDead3D.Add(akWho)
    elseif abNow
        DPLC:Plugin.UnregisterSoldier3D(akWho)
        akWho.DisableNoWait()
        akWho.Delete()
    else
        Linger(ctl, akWho, abStopCombat)
    endif
EndFunction

Function Linger(DPLC:Controller ctl, Actor akWho, bool abStopCombat = true) global
    if !akWho
        return
    endif
    if !ctl.PLingering
        ctl.PLingering = new Actor[0]
        ctl.PLingerSince = new float[0]
    endif
    if akWho.IsDead()
        KeepOrDelete(ctl, akWho)
        return
    endif
    DPLC:MoraleAndCrowd.Sandbox(ctl, akWho, false)  ; deleted later: out of the collection now
    if ctl.PLingering.Length >= 120  ; never grows without end
        DPLC:Plugin.UnregisterSoldier3D(akWho)
        akWho.DisableNoWait()
        akWho.Delete()
        return
    endif
    if abStopCombat
        akWho.StopCombat()  ; no EvaluatePackage: it would cancel a fall-back walk
    endif
    ctl.PLingering.Add(akWho)
    ctl.PLingerSince.Add(Utility.GetCurrentRealTime())
EndFunction

Function CheckLingering(DPLC:Controller ctl, Actor akPlayer) global
    if !ctl.PLingering || ctl.PLingering.Length == 0
        return
    endif
    float now = Utility.GetCurrentRealTime()
    ; Where each one is, in one DLL call (seen 2026-11-21: after a battle each tick still
    ; took 0.2-0.4 s, three waiting calls a man); line of sight only for a few a tick.
    Actor[] lingering = ctl.PLingering
    float[] since0 = ctl.PLingerSince
    float[] dist = DPLC:Plugin.GroupDistances(lingering, akPlayer)
    float far = ctl.LINGER_FAR
    float maxAge = ctl.LINGER_MAX
    float seenAge = ctl.LINGER_SEEN
    int looks = ctl.LINGER_PER_TICK
    int k = lingering.Length - 1
    while k >= 0
        Actor a = lingering[k]
        float since = now - since0[k]
        float d = 0.0
        if k < dist.Length
            d = dist[k]
        endif
        bool go = !a || since < 0.0 || since > maxAge || d > far
        if !go && d > -1.5 && since > seenAge && looks > 0
            looks -= 1
            go = !akPlayer.HasDetectionLOS(a)
        endif
        if a && d < -1.5  ; dead
            ; Seen 2026-11-13 (USS Riptide): our men killed by the game's own Gunners after
            ; the fight was won left the garrison's number as it was.
            Faction mm = Game.GetFormFromFile(ctl.MINUTEMEN_FACTION, "Fallout4.esm") as Faction
            if mm && a.IsInFaction(mm)
                DPLC:Plugin.MenKilled(a.GetPositionX(), a.GetPositionY(), 1.0)
            endif
            KeepOrDelete(ctl, a)
            go = true
        elseif go && a
            if !a.IsDead()
                DPLC:Plugin.UnregisterSoldier3D(a)
            endif
            DPLC:MoraleAndCrowd.StopRunning(ctl, a)  ; the alias would keep it
            a.Disable()
            a.Delete()
        endif
        if go
            lingering.Remove(k)
            since0.Remove(k)
        endif
        k -= 1
    endwhile
EndFunction

Function ClearDead3D(DPLC:Controller ctl, Actor akPlayer) global
    if !ctl.PDead3D || ctl.PDead3D.Length == 0 || (ctl.PBattle3DMarker && akPlayer.GetDistance(ctl.PBattle3DMarker) < ctl.BATTLE3D_LEAVE)
        return
    endif
    if ctl.PSOSMarker && akPlayer.GetDistance(ctl.PSOSMarker) < ctl.BATTLE3D_LEAVE
        return  ; the bodies of an ambush lie there until he has left too
    endif
    int k = 0
    while k < ctl.PDead3D.Length
        if ctl.PDead3D[k]
            ctl.PDead3D[k].Delete()
        endif
        k += 1
    endwhile
    ctl.PDead3D = new Actor[0]
EndFunction

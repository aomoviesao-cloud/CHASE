Scriptname DPLC:Inside3D Hidden
{The player inside the place of an assault (2026-11-21). The game's own people inside stand
 for those of theirs the war counts inside: fewer in the war than in the game = some are
 found dead (our men's fight there before he came); more = extras come (capped). While he
 is in, the war's hourly inside rounds wait and every kill counts once. A few of our men
 follow him in (they step through each door behind him). All of theirs dead, or the last
 few giving up once none stands where he is, takes the place (and the sector).}

; Every tick (indoors too).
Function Check(DPLC:Controller ctl) global
    int battle = ctl.PInsideBattle
    if ctl.PTickOutdoors
        if battle != 0
            EndSession(ctl, false)
        endif
        return
    endif
    int[] here = DPLC:Plugin.InsideBattleHere()
    if here.Length < 3
        if battle != 0
            EndSession(ctl, false)  ; another interior: he left the place
        endif
        return
    endif
    int[] entryTargets = new int[0]
    Cell entryCell = None
    if battle != here[0]
        if battle != 0
            EndSession(ctl, false)
        endif
        Actor entrant = DPLC:WorldData.Me(ctl)
        entryCell = entrant.GetParentCell()
        if !StartSession(ctl, here, entryTargets)
            return
        endif
    endif
    Actor player = DPLC:WorldData.Me(ctl)
    Cell room = player.GetParentCell()
    if ctl.PInsideCells.Find(room) < 0
        if room == entryCell
            NewRoom(ctl, room, player, entryTargets)
        else
            NewRoom(ctl, room, player, DPLC:Plugin.SweepTargets(ctl.PInsideLoc, ctl.PInsideFaction))
        endif
        DPLC:Plugin.PerfMark("InsideRoom")
    endif
    ; Each group read once a tick, in one DLL call each (seen 2026-11-21: asking every
    ; one in turn cost 0.5-1.1 s a tick inside, each call waiting for a frame).
    Actor[] targets = ctl.PInsideTargets
    Actor[] extras = ctl.PInsideExtras
    Actor[] men = ctl.PInsideSquad
    float[] tf = DPLC:Plugin.GroupFlags(targets, player)  ; [flags, distance] a man
    float[] xf = DPLC:Plugin.GroupFlags(extras, player)
    float[] sf = DPLC:Plugin.GroupFlags(men, player)
    KeepSquadClose(ctl, player, targets, tf, extras, xf, men, sf)
    Report(ctl, targets, tf, extras, xf, men, sf)
EndFunction

; Flags from GroupFlags: 1 dead, 2 gone, 4 disabled, 8 in the player's room, 16 fighting.
bool Function Standing(float[] afFlags, int aiIndex) global  ; alive, there, not lying in wait
    int f = afFlags[aiIndex * 2] as int
    return Math.LogicalAnd(f, 7) == 0
EndFunction

bool Function HasFlag(float[] afFlags, int aiIndex, int aiFlag) global
    return Math.LogicalAnd(afFlags[aiIndex * 2] as int, aiFlag) != 0
EndFunction

bool Function StartSession(DPLC:Controller ctl, int[] aiHere, int[] aiEntryTargets) global
    int battle = aiHere[0]
    int extrasLeft = 0
    if ctl.PInsideLastBattle == battle
        extrasLeft = ctl.PInsideExtrasLeft
    endif
    Location loc = Game.GetFormFromFile(aiHere[2], "Fallout4.esm") as Location
    string side = DPLC:Plugin.BattleFactionOf(battle)
    Faction fac = Game.GetFormFromFile(DPLC:SettlementWar.FactionFormOf(ctl, side), "Fallout4.esm") as Faction
    int gameHeads = aiHere[1]
    if loc && fac
        int[] ids = DPLC:Plugin.SweepTargets(loc, fac)
        int i = 0
        while i < ids.Length
            aiEntryTargets.Add(ids[i])
            i += 1
        endwhile
        int liveHere = ids.Length
        if liveHere == 0
            gameHeads = 0
        elseif gameHeads <= 0
            gameHeads = liveHere
        endif
    endif
    DPLC:Plugin.PerfMark("InsideScan")
    float[] entry = DPLC:Plugin.EnterInside(battle, gameHeads, extrasLeft)
    if entry.Length < 4 || entry[0] < 0.5
        return false
    endif
    ctl.PInsideBattle = battle
    ctl.PInsideLastBattle = battle
    ctl.PInsideExtrasLeft = 0
    ctl.PInsideLoc = loc
    ctl.PInsideSide = side
    ctl.PInsideFaction = fac
    ctl.PInsideSweep = entry[1]
    ctl.PInsideExtrasPending = entry[2] as int
    ctl.PInsideCells = new Cell[0]
    ctl.PInsideTargets = new Actor[0]
    ctl.PInsideExtras = new Actor[0]
    ctl.PInsideSquad = new Actor[0]
    ; Our men: a few of those in the battle come in behind him (the rest hold the yard).
    float[] s = DPLC:Plugin.BattleState(battle)
    int men = DPLC:Plugin.InsideSquadMax()
    if s.Length >= 4 && s[3] < men
        men = s[3] as int
    endif
    Actor player = DPLC:WorldData.Me(ctl)
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    RefCollectionAlias follow = ctl.GetAlias(ctl.INSIDE_SQUAD_ALIAS) as RefCollectionAlias
    int k = 0
    while soldier && k < men
        Actor man = player.PlaceActorAtMe(soldier)
        if man
            ctl.PInsideSquad.Add(man)
        endif
        k += 1
    endwhile
    DPLC:AmbientWorld3D.AssignNamedSoldiers(ctl.PInsideSquad, DPLC:Plugin.BattleZone(battle), DPLC:Plugin.BattlePlace(battle), battle, 2)
    k = 0
    while follow && k < ctl.PInsideSquad.Length  ; after the names: a named one takes a man's place
        if ctl.PInsideSquad[k]
            follow.AddRef(ctl.PInsideSquad[k])
        endif
        k += 1
    endwhile
    DPLC:Plugin.PerfMark("InsideSquad")
    BehindPlayer(ctl, ctl.PInsideSquad, player)
    DPLC:Plugin.PerfMark("InsidePlaceSquad")
    string note = "Battle #" + battle + ": you go in."
    if ctl.PInsideSquad.Length > 0
        note += " " + ctl.PInsideSquad.Length + " of our men follow you."
    endif
    Debug.Notification(note)
    DPLC:Plugin.NoteDiagnostic("Battle #" + battle + " inside: " + aiHere[1] + " of the game's people, found dead " + ((entry[1] * 100.0) as int) + "%, extras " + (entry[2] as int) + ", squad " + ctl.PInsideSquad.Length + " (follow alias " + (follow != None) + ")")
    return true
EndFunction

; A room he has not been in since he came in: some of theirs found dead (our men's fight
; there before), extras where theirs stand, our men step in behind him.
Function NewRoom(DPLC:Controller ctl, Cell akRoom, Actor akPlayer, int[] aiTargets) global
    ctl.PInsideCells.Add(akRoom)
    Actor[] there = DPLC:SettlementWar.ActorsOf(ctl, aiTargets)
    Actor[] fresh = new Actor[0]
    int k = 0
    while k < there.Length
        if there[k] && ctl.PInsideTargets.Find(there[k]) < 0 && ctl.PInsideExtras.Find(there[k]) < 0  ; (the DLL lists only the living)
            fresh.Add(there[k])
        endif
        k += 1
    endwhile
    int dead = Math.Floor(fresh.Length * ctl.PInsideSweep + 0.5)
    if dead > 0
        Actor[] gone = new Actor[0]
        k = 0
        while k < dead && k < fresh.Length
            gone.Add(fresh[k])
            k += 1
        endwhile
        DPLC:SettlementWar.KillAll(ctl, gone)
    endif
    k = dead
    while k < fresh.Length
        ctl.PInsideTargets.Add(fresh[k])
        k += 1
    endwhile
    ; extras: next to one of theirs standing here (on their navmesh), or further into the
    ; room when no generic defenders of the game's own stand here (e.g. unique NPCs only)
    int extras = ctl.PInsideExtrasPending
    if extras > 0 && (fresh.Length > dead || ctl.PInsideTargets.Length == 0)
        ActorBase base = DPLC:MoraleAndCrowd.EnemyBase(ctl, ctl.PInsideSide)
        int e = 0
        while base && e < extras
            Actor a = None
            if fresh.Length > dead
                Actor host = fresh[dead + (e % (fresh.Length - dead))]
                a = host.PlaceActorAtMe(base)
                if a
                    a.MoveTo(host, Utility.RandomFloat(-150.0, 150.0), Utility.RandomFloat(-150.0, 150.0), 0.0)
                endif
            else
                a = akPlayer.PlaceActorAtMe(base)
                if a
                    float ahead = akPlayer.GetAngleZ() + Utility.RandomFloat(-55.0, 55.0)
                    float dist = Utility.RandomFloat(450.0, 850.0)
                    a.MoveTo(akPlayer, dist * Math.Sin(ahead), dist * Math.Cos(ahead), 0.0)
                endif
            endif
            if a
                a.MoveToNearestNavmeshLocation()  ; indoors: no ground data, the navmesh
                ctl.PInsideExtras.Add(a)
            endif
            e += 1
        endwhile
        ctl.PInsideExtrasPending = 0
    endif
    if ctl.PInsideCells.Length > 1
        BehindPlayer(ctl, ctl.PInsideSquad, akPlayer)  ; through the door behind him
    endif
EndFunction

Function BehindPlayer(DPLC:Controller ctl, Actor[] akMen, Actor akPlayer) global
    if !akMen || akMen.Length == 0 || !akPlayer
        return
    endif
    float px = akPlayer.GetPositionX()
    float py = akPlayer.GetPositionY()
    float pz = akPlayer.GetPositionZ()
    float ahead = akPlayer.GetAngleZ()
    float back = ahead + 180.0
    float[] cover = DPLC:Plugin.TacticalCoverSpots(px, py, pz, ahead, akMen.Length, 550.0)
    int ci = 0
    int k = 0
    while k < akMen.Length
        Actor man = akMen[k]
        if man && !man.IsDead()
            if cover && ci + 2 < cover.Length
                float tx = cover[ci]
                float ty = cover[ci + 1]
                float tz = cover[ci + 2]
                man.MoveTo(akPlayer, tx - px, ty - py, tz - pz, false)
                man.SetAngle(0.0, 0.0, ahead)
                man.MoveToNearestNavmeshLocation()
                ci += 3
            else
                float angle = back + Utility.RandomFloat(-35.0, 35.0)
                float dist = Utility.RandomFloat(120.0, 260.0)
                man.MoveTo(akPlayer, dist * Math.Sin(angle), dist * Math.Cos(angle), 0.0)
                man.MoveToNearestNavmeshLocation()  ; indoors: no ground data, the navmesh
            endif
        endif
        k += 1
    endwhile
EndFunction

; Each one idle runs at one of theirs alive in the room (seen 2026-11-21: the follow
; package alone had them walk in behind the player), or runs up to the player when left
; behind; far behind, steps up behind him.
Function KeepSquadClose(DPLC:Controller ctl, Actor akPlayer, Actor[] akTargets, float[] afTf, Actor[] akExtras, float[] afXf, Actor[] akMen, float[] afSf) global
    Actor foe = None
    int t = 0
    while !foe && t < akTargets.Length && t * 2 < afTf.Length
        if Standing(afTf, t) && HasFlag(afTf, t, 8)  ; in his room
            foe = akTargets[t]
        endif
        t += 1
    endwhile
    t = 0
    while !foe && t < akExtras.Length && t * 2 < afXf.Length
        if Standing(afXf, t)
            foe = akExtras[t]
        endif
        t += 1
    endwhile
    Var[] toFoe = new Var[2]
    toFoe[0] = foe
    toFoe[1] = 1.0  ; run
    Var[] toPlayer = new Var[2]
    toPlayer[0] = akPlayer
    toPlayer[1] = 1.0
    float leftBehind = ctl.INSIDE_SQUAD_LEFT_BEHIND
    float runFrom = ctl.INSIDE_SQUAD_RUN_FROM
    int k = 0
    while k < akMen.Length && k * 2 < afSf.Length
        Actor man = akMen[k]
        if man && Standing(afSf, k) && !HasFlag(afSf, k, 16)
            float away = afSf[k * 2 + 1]
            if away > leftBehind
                Actor[] one = new Actor[1]
                one[0] = man
                BehindPlayer(ctl, one, akPlayer)
            elseif foe
                man.StartCombat(foe)
                man.CallFunctionNoWait("PathToReference", toFoe)
            elseif away > runFrom
                man.CallFunctionNoWait("PathToReference", toPlayer)
            endif
        endif
        k += 1
    endwhile
EndFunction

; Kills since the last tick (each counted once) and our men lost, to the war.
Function Report(DPLC:Controller ctl, Actor[] akTargets, float[] afTf, Actor[] akExtras, float[] afXf, Actor[] akMen, float[] afSf) global
    bool roomEmpty = true  ; none of theirs standing in his room (one lying in wait is not)
    int k = 0
    while roomEmpty && k < akTargets.Length && k * 2 < afTf.Length
        roomEmpty = !(Standing(afTf, k) && HasFlag(afTf, k, 8))
        k += 1
    endwhile
    k = 0
    while roomEmpty && k < akExtras.Length && k * 2 < afXf.Length
        roomEmpty = !(Standing(afXf, k) && HasFlag(afXf, k, 8))
        k += 1
    endwhile
    int kills = TakeDead(ctl, akTargets, afTf, false) + TakeDead(ctl, akExtras, afXf, true)
    float ours = TakeDead(ctl, akMen, afSf, true) as float
    int battle = ctl.PInsideBattle
    int r = DPLC:Plugin.InsideReport(battle, kills, ours, roomEmpty)
    if r == 2
        GiveUp(ctl)
        Debug.Notification("Battle #" + battle + ": the place is ours.")
        EndSession(ctl, true)
    elseif r == 0
        EndSession(ctl, true)  ; settled otherwise meanwhile (lost, the game cleared it)
    endif
EndFunction

; As CountNewDead, from the flags read this tick (no more calls but for the spawned dead).
int Function TakeDead(DPLC:Controller ctl, Actor[] akGroup, float[] afFlags, bool abSpawned) global
    int n = 0
    int k = akGroup.Length - 1
    while k >= 0
        if k * 2 < afFlags.Length && (HasFlag(afFlags, k, 1) || HasFlag(afFlags, k, 2))
            if HasFlag(afFlags, k, 1)
                n += 1
                if abSpawned && akGroup[k]
                    DPLC:Battle3D.KeepOrDelete(ctl, akGroup[k])
                endif
            endif
            akGroup.Remove(k)
        endif
        k -= 1
    endwhile
    return n
EndFunction
; The dead of a group not counted yet (taken out of the list once counted).
; abSpawned: ours and the extras (their bodies are deleted later, ClearDead3D); the game's
; own stay where they fell.
int Function CountNewDead(DPLC:Controller ctl, Actor[] akGroup, bool abSpawned) global
    int n = 0
    int k = akGroup.Length - 1
    while k >= 0
        Actor a = akGroup[k]
        if !a || a.IsDead() || a.IsDeleted()
            if a && a.IsDead()
                n += 1
                if abSpawned
                    DPLC:Battle3D.KeepOrDelete(ctl, a)
                endif
            endif
            akGroup.Remove(k)
        endif
        k -= 1
    endwhile
    return n
EndFunction

; The last of them throw down their weapons.
Function GiveUp(DPLC:Controller ctl) global
    ActorValue temper = Game.GetAggressionAV()
    Actor[] all = new Actor[0]
    DPLC:Battle3D.AddAll(ctl, all, ctl.PInsideTargets)
    DPLC:Battle3D.AddAll(ctl, all, ctl.PInsideExtras)
    int given = 0
    int k = 0
    while k < all.Length
        Actor a = all[k]
        if a && !a.IsDead()
            a.StopCombat()
            a.SetValue(temper, 0.0)
            a.SetValue(Game.GetConfidenceAV(), 0.0)
            a.EvaluatePackage()
            DPLC:MoraleAndCrowd.HandsUp(ctl, a)  ; hands up, then kneeling, hands tied
            given += 1
        endif
        k += 1
    endwhile
    if given > 0
        Debug.Notification(given + " of them throw down their weapons.")
    endif
EndFunction

; He came out (or it is over): the war's rounds go on with who is left; our men rejoin
; the yard (deleted unseen), extras alive are remembered and deleted (they come back if
; he goes in again).
Function EndSession(DPLC:Controller ctl, bool abOver) global
    int battle = ctl.PInsideBattle
    if !abOver
        int kills = CountNewDead(ctl, ctl.PInsideTargets, false) + CountNewDead(ctl, ctl.PInsideExtras, true)
        float ours = CountNewDead(ctl, ctl.PInsideSquad, true) as float
        if kills > 0 || ours > 0.0
            DPLC:Plugin.InsideReport(battle, kills, ours, false)
        endif
        DPLC:Plugin.LeaveInside(battle)
    endif
    RefCollectionAlias follow = ctl.GetAlias(ctl.INSIDE_SQUAD_ALIAS) as RefCollectionAlias
    if follow
        follow.RemoveAll()
    endif
    int alive = ctl.PInsideExtrasPending
    int k = 0
    while k < ctl.PInsideExtras.Length
        Actor x = ctl.PInsideExtras[k]
        if x && !x.IsDead()
            alive += 1
        endif
        DPLC:Battle3D.KeepOrDelete(ctl, x, !abOver)
        k += 1
    endwhile
    if abOver
        alive = 0
    endif
    ctl.PInsideExtrasLeft = alive
    k = 0
    while k < ctl.PInsideSquad.Length
        DPLC:Battle3D.KeepOrDelete(ctl, ctl.PInsideSquad[k], !abOver)
        k += 1
    endwhile
    DPLC:Plugin.NoteDiagnostic("Battle #" + battle + " inside: session over (" + abOver + "), extras left " + alive)
    ctl.PInsideBattle = 0
    ctl.PInsideCells = new Cell[0]
    ctl.PInsideTargets = new Actor[0]
    ctl.PInsideExtras = new Actor[0]
    ctl.PInsideSquad = new Actor[0]
    ctl.PInsideExtrasPending = 0
EndFunction

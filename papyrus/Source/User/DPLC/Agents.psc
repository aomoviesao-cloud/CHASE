Scriptname DPLC:Agents Hidden
{The command window's Agents and Relief tabs (2026-11-22), the leaders our agents find,
 and the relief we send when it reaches a fight the player is in.
 Agents work from The Castle (none before it is ours). Only the Gunners and the Institute
 keep spies among our settlers (the Brotherhood sees from the air). A leader found is marked for the
 player; his death (seen by the game) weakens his sector. Relief goes to a convoy under
 ambush, a settlement or a sector of ours under attack, from the reserve or from a
 sector's garrison, and marches there.}

; ---------------------------------------------------------------- agents

; The missions as listed: scout, burn stores, rally settlers, find their leader, hunt spies.
int[] Function MissionIds() global
    int[] ids = new int[5]
    ids[0] = 0
    ids[1] = 1
    ids[2] = 2
    ids[3] = 4
    ids[4] = 5
    return ids
EndFunction

string Function MissionBlurb(int aiMission) global
    if aiMission == 0
        return "Their numbers and plans known for a few days; an attack from there is seen as it sets out."
    elseif aiMission == 1
        return "Their stores burn: the sector is weaker for a few days. Only the Gunners and the Brotherhood keep stores."
    elseif aiMission == 2
        return "The settlers of an occupied settlement get ready: they rise sooner."
    elseif aiMission == 4
        return "The agent finds who leads the sector and stays there: go to him and he tells you where the leader is, or mark the leader from here. Deal with him yourself: his death weakens the sector."
    endif
    return "Look for their spies among our settlers: fewer of our plans leak."
EndFunction

Function RefreshTargets(DPLC:Controller ctl) global
    int mission = ctl.PSpyMissionNow
    if mission == 2
        ctl.PSpyTargets = DPLC:Plugin.OrderTargets(ctl.ORDER_LIBERATE, ctl.PTickX, ctl.PTickY)
    elseif mission == 5
        ctl.PSpyTargets = new string[0]
    else
        ctl.PSpyTargets = DPLC:Plugin.SpyTargetsFor(mission)
    endif
    if !ctl.PSpyTargets || ctl.PSpyTargetIndex >= ctl.PSpyTargets.Length || ctl.PSpyTargetIndex < 0
        ctl.PSpyTargetIndex = 0
    endif
EndFunction

Function RenderAgents(DPLC:Controller ctl) global
    int[] ids = MissionIds()
    if ids.Find(ctl.PSpyMissionNow) < 0
        ctl.PSpyMissionNow = 0
    endif
    int mission = ctl.PSpyMissionNow
    string[] missions = new string[ids.Length]
    int i = 0
    while i < ids.Length
        missions[i] = DPLC:Plugin.SpyMissionName(ids[i])
        i += 1
    endwhile
    bool ready = DPLC:Plugin.SpiesReady()
    string[] targets = new string[0]
    int pick = -1
    if ready
        RefreshTargets(ctl)
        if mission == 2
            targets = DPLC:Plugin.TargetNames(1, ctl.PSpyTargets)
        elseif mission != 5
            targets = DPLC:Plugin.TargetNames(0, ctl.PSpyTargets)
        endif
        if targets.Length > 0
            pick = ctl.PSpyTargetIndex
        endif
    endif
    string[] agents = DPLC:Plugin.SpyAgentRows()
    string info = "AGENTS\n"
    if !ready
        info += "Agents work from The Castle. Take it and hold it.\n\nUntil then all we know comes from those who see it: our posts, footholds and lookouts. An attack nobody sees is known only when it is almost there.\n"
    else
        info += missions[ids.Find(mission)] + "\n" + MissionBlurb(mission) + "\n\n"
        if mission == 5
            info += "Target: our settlers\n"
        elseif targets.Length == 0
            info += "Target: none\n"
        else
            info += "Target: " + targets[pick] + "\n"
        endif
        float chance = DPLC:Plugin.SpyChanceNow(mission)
        if chance < 0.0
            info += "No named soldier free to go.\n"
        else
            info += "Chance: about " + ((chance * 100.0) as int) + "%. Back in about a day.\n"
        endif
    endif
    float leak = DPLC:Plugin.EnemySpyLevel()
    string many = "few"
    if leak >= 0.3
        many = "many"
    elseif leak >= 0.15
        many = "some"
    endif
    info += "\nTheir spies among our settlers: " + many + ". Only the Gunners and the Institute keep them; the Brotherhood watches from its vertibirds instead."
    if ctl.PWindowNote != ""
        info += "\n\n" + ctl.PWindowNote
    endif
    string[] b = new string[0]
    b.Add("Enter|X|Send the agent")
    b.Add("F|Y|Find our agent")
    b.Add("L|Select|Mark their leader")
    b.Add("Tab|B|Close")
    DPLC:CommandWindow.WindowShow(ctl, "C.H.A.S.E. Agents", info, "Mission", missions, ids.Find(mission), "Target", targets, pick, "Agents", agents, -1, b)
EndFunction

string Function SendAgent(DPLC:Controller ctl) global
    if !DPLC:Plugin.SpiesReady()
        return "Agents work from The Castle: take it first."
    endif
    RefreshTargets(ctl)
    string target = ""
    if ctl.PSpyMissionNow != 5
        if !ctl.PSpyTargets || ctl.PSpyTargets.Length == 0
            return "No target for this mission."
        endif
        target = ctl.PSpyTargets[ctl.PSpyTargetIndex]
    endif
    if DPLC:Plugin.SendSpy(ctl.PSpyMissionNow, target) > 0
        return "The agent is on the way. Report in about a day."
    endif
    return "Refused: no named soldier free, or not a target for this mission."
EndFunction

; ---------------------------------------------------------------- relief

string[] Function ReliefKindNames() global
    string[] k = new string[3]
    k[0] = "Convoy under attack"
    k[1] = "Settlement of ours"
    k[2] = "Sector of ours"
    return k
EndFunction

string Function ReliefSourceName(DPLC:Controller ctl, string asId) global
    if asId == ""
        return "The reserve"
    endif
    return DPLC:Plugin.ZoneName(DPLC:Plugin.FindZone(asId))
EndFunction

Function RenderRelief(DPLC:Controller ctl) global
    int kind = ctl.PReliefKind
    if kind < 0 || kind > 2
        kind = 0
        ctl.PReliefKind = 0
    endif
    ctl.PReliefTargets = DPLC:Plugin.ReliefTargets(kind)
    if ctl.PReliefTargetIndex < 0 || ctl.PReliefTargetIndex >= ctl.PReliefTargets.Length
        ctl.PReliefTargetIndex = 0
    endif
    string[] targetNames = DPLC:Plugin.ReliefTargetNames(kind, ctl.PReliefTargets)
    ctl.PReliefSources = DPLC:Plugin.ReliefSources()
    if ctl.PReliefSourceIndex < 0 || ctl.PReliefSourceIndex >= ctl.PReliefSources.Length
        ctl.PReliefSourceIndex = 0
    endif
    string[] sourceNames = new string[ctl.PReliefSources.Length]
    int i = 0
    while i < ctl.PReliefSources.Length
        sourceNames[i] = ReliefSourceName(ctl, ctl.PReliefSources[i])
        i += 1
    endwhile
    string from = ctl.PReliefSources[ctl.PReliefSourceIndex]
    float can = DPLC:Plugin.ReliefMenAt(from)
    if ctl.PReliefMen > can as int
        ctl.PReliefMen = can as int
    endif
    if ctl.PReliefMen < 1 && can >= 1.0
        ctl.PReliefMen = 1
    endif
    string info = "RELIEF\n"
    int pick = -1
    if ctl.PReliefTargets.Length == 0
        info += "Nothing of this kind is under attack that we know of.\n(An attack nobody saw coming is known only when it is almost there.)\n"
    else
        pick = ctl.PReliefTargetIndex
        string target = ctl.PReliefTargets[pick]
        info += "To: " + targetNames[pick] + "\n"
        info += "From: " + sourceNames[ctl.PReliefSourceIndex] + " (" + (can as int) + " men)\n"
        info += "Men: " + ctl.PReliefMen + "\n"
        float hours = DPLC:Plugin.ReliefHoursTo(kind, target, from)
        if hours >= 0.0
            info += "There in about " + (((hours * 10.0) as int) as float / 10.0) + " h.\n"
        endif
        info += "\nThey march by the roads; enemy ground on the way costs men. Before the attack they stay to hold the place; in the fight they join it; to a convoy they break the ambush or come too late."
        if from != ""
            info += " The sector they leave is that much weaker until they are back."
        endif
    endif
    string[] going = DPLC:Plugin.OurReliefRows()
    if going.Length > 0
        info += "\n\nOn the way:"
        i = 0
        while i < going.Length && i < 5
            info += "\n- " + going[i]
            i += 1
        endwhile
    endif
    if ctl.PWindowNote != ""
        info += "\n\n" + ctl.PWindowNote
    endif
    string[] b = new string[0]
    b.Add("Q|L2|Men -5")
    b.Add("E|R2|Men +5")
    b.Add("R|L3|All of them")
    b.Add("Enter|X|Send relief")
    b.Add("Tab|B|Close")
    DPLC:CommandWindow.WindowShow(ctl, "C.H.A.S.E. Relief", info, "Help", ReliefKindNames(), kind, "Target", targetNames, pick, "From", sourceNames, ctl.PReliefSourceIndex, b)
EndFunction

string Function SendRelief(DPLC:Controller ctl) global
    if !ctl.PReliefTargets || ctl.PReliefTargets.Length == 0
        return "Nothing to send them to."
    endif
    string target = ctl.PReliefTargets[ctl.PReliefTargetIndex]
    string from = ""
    if ctl.PReliefSources && ctl.PReliefSourceIndex < ctl.PReliefSources.Length
        from = ctl.PReliefSources[ctl.PReliefSourceIndex]
    endif
    if ctl.PReliefMen < 1
        return "No men to send."
    endif
    if DPLC:Plugin.SendRelief(ctl.PReliefKind, target, ctl.PReliefMen as float, from) > 0
        return ctl.PReliefMen + " men are on their way."
    endif
    return "Refused: they would come too late, or there are no men to send."
EndFunction

; ---------------------------------------------------------------- rows and buttons

Function Row(DPLC:Controller ctl, int aiList, int aiIndex) global
    if ctl.PWindowScreen == ctl.WINDOW_AGENTS
        int[] ids = MissionIds()
        if aiList == 1 && aiIndex >= 0 && aiIndex < ids.Length
            ctl.PSpyMissionNow = ids[aiIndex]
            ctl.PSpyTargetIndex = 0
        elseif aiList == 2 && aiIndex >= 0
            ctl.PSpyTargetIndex = aiIndex
        endif
    elseif ctl.PWindowScreen == ctl.WINDOW_RELIEF
        if aiList == 1 && aiIndex >= 0 && aiIndex < 3
            ctl.PReliefKind = aiIndex
            ctl.PReliefTargetIndex = 0
        elseif aiList == 2 && aiIndex >= 0
            ctl.PReliefTargetIndex = aiIndex
        elseif aiList == 3 && aiIndex >= 0
            ctl.PReliefSourceIndex = aiIndex
        endif
    endif
EndFunction

; True when the window closed.
bool Function Button(DPLC:Controller ctl, int aiIndex) global
    string note = ""
    if ctl.PWindowScreen == ctl.WINDOW_AGENTS
        if aiIndex == 0
            note = SendAgent(ctl)
        elseif aiIndex == 1
            note = FindOurAgent(ctl)
        elseif aiIndex == 2
            note = MarkLeader(ctl)
        else
            DPLC:CommandWindow.CloseWindow(ctl)
            return true
        endif
    else
        if aiIndex == 0
            ctl.PReliefMen -= 5
            if ctl.PReliefMen < 1
                ctl.PReliefMen = 1
            endif
        elseif aiIndex == 1
            ctl.PReliefMen += 5
        elseif aiIndex == 2
            string from = ""
            if ctl.PReliefSources && ctl.PReliefSourceIndex < ctl.PReliefSources.Length
                from = ctl.PReliefSources[ctl.PReliefSourceIndex]
            endif
            ctl.PReliefMen = DPLC:Plugin.ReliefMenAt(from) as int
        elseif aiIndex == 3
            note = SendRelief(ctl)
        else
            DPLC:CommandWindow.CloseWindow(ctl)
            return true
        endif
    endif
    ctl.PWindowNote = note
    if note != ""
        DPLC:CommandWindow.WindowToast(ctl, note)
    endif
    return false
EndFunction

; ---------------------------------------------------------------- leaders

; An agent found the leader of a sector: the first of its Boss references alive, not
; essential or protected, is marked (the C.H.A.S.E. target marker) and watched.
Function OnLeaderFound(DPLC:Controller ctl, int i) global
    int zone = DPLC:Plugin.EventZone(i)
    int[] refs = DPLC:Plugin.ZoneLeaderRefs(zone)
    Actor leader = None
    int k = 0
    while k < refs.Length && !leader
        Actor a = Game.GetFormFromFile(refs[k], "Fallout4.esm") as Actor
        if a && !a.IsDead() && !a.IsEssential()
            ActorBase base = a.GetActorBase()
            if !base || !base.IsProtected()
                leader = a
            endif
        endif
        k += 1
    endwhile
    string place = DPLC:Plugin.ZoneName(zone)
    if !leader
        Debug.Notification("Our agent found no leader alive at " + place + ".")
        return
    endif
    if !ctl.PLeaderRefs || !ctl.PLeaderAgents || ctl.PLeaderAgents.Length != ctl.PLeaderRefs.Length
        ctl.PLeaderRefs = new Actor[0]
        ctl.PLeaderZones = new int[0]
        ctl.PLeaderAgents = new string[0]
    endif
    if ctl.PLeaderRefs.Find(leader) < 0 && ctl.PLeaderRefs.Length < 20
        ctl.PLeaderRefs.Add(leader)
        ctl.PLeaderZones.Add(zone)
        ctl.PLeaderAgents.Add(DPLC:Plugin.EventNote(i))  ; the agent's name
        ctl.RegisterForRemoteEvent(leader, "OnDeath")
    endif
    ; No marker by itself (2026-11-22): our agent there shows the way, or the Agents tab
    ; marks him when asked.
    Debug.Notification("The leader at " + place + " is " + leader.GetDisplayName() + ". Our agent there knows where.")
EndFunction

Actor Function LeaderOf(DPLC:Controller ctl, int aiZone) global
    Actor[] refs = ctl.PLeaderRefs
    int[] zones = ctl.PLeaderZones
    int k = 0
    while refs && k < refs.Length
        if zones[k] == aiZone && refs[k] && !refs[k].IsDead()
            return refs[k]
        endif
        k += 1
    endwhile
    return None
EndFunction

; The name of our agent in a sector: the one on a mission there, else the one staying with
; a leader he found.
string Function AgentNameIn(DPLC:Controller ctl, string asZone) global
    string name = DPLC:Plugin.SpyAgentNameIn(asZone)
    if name != ""
        return name
    endif
    int zone = DPLC:Plugin.FindZone(asZone)
    int k = 0
    while ctl.PLeaderZones && ctl.PLeaderAgents && k < ctl.PLeaderZones.Length && k < ctl.PLeaderAgents.Length
        if ctl.PLeaderZones[k] == zone && ctl.PLeaderAgents[k] != ""
            return ctl.PLeaderAgents[k]
        endif
        k += 1
    endwhile
    return ""
EndFunction

string Function CompassWord(float afHeading) global
    string[] w = new string[8]
    w[0] = "north"
    w[1] = "north-east"
    w[2] = "east"
    w[3] = "south-east"
    w[4] = "south"
    w[5] = "south-west"
    w[6] = "west"
    w[7] = "north-west"
    int i = Math.Floor((afHeading + 22.5) / 45.0) as int
    return w[i % 8]
EndFunction

; The player reached our agent: he says where their leader is (no marker).
Function AgentSpeaks(DPLC:Controller ctl, Actor akAgent, int aiZone) global
    Actor leader = LeaderOf(ctl, aiZone)
    if !leader
        Debug.Notification("Our agent: nothing on their leader yet.")
        return
    endif
    string name = leader.GetDisplayName()
    if leader.IsInInterior() || leader.GetWorldSpace() != akAgent.GetWorldSpace()
        Location where = leader.GetCurrentLocation()
        if where
            Debug.Notification("Our agent: their leader, " + name + ", is inside " + where.GetName() + ".")
        else
            Debug.Notification("Our agent: their leader, " + name + ", is inside, not far.")
        endif
        return
    endif
    float dx = leader.GetPositionX() - akAgent.GetPositionX()
    float dy = leader.GetPositionY() - akAgent.GetPositionY()
    int meters = (Math.Sqrt(dx * dx + dy * dy) / 70.0) as int
    meters = (meters / 10) * 10
    Debug.Notification("Our agent: their leader, " + name + ", is about " + meters + " m to the " + CompassWord(DPLC:Watch.HeadingOf(dx, dy)) + ".")
EndFunction

; Asked in the Agents tab: a marker on our agent (or where he works), or on a leader found.
string Function FindOurAgent(DPLC:Controller ctl) global
    if ctl.PAgentActor && !ctl.PAgentActor.IsDead()
        DPLC:HolotapeUI.ShowMarker(ctl, ctl.PAgentActor, DPLC:HolotapeUI.ZoneNameLocation(ctl, DPLC:Plugin.FindZone(ctl.PAgentZone)))
        return "Our agent is marked on your map."
    endif
    string[] zones = DPLC:AmbientWorld3D.AgentZones(ctl)
    if zones.Length == 0
        return "None of our agents is out."
    endif
    string pick = zones[0]
    if ctl.PSpyTargets && ctl.PSpyTargetIndex < ctl.PSpyTargets.Length && zones.Find(ctl.PSpyTargets[ctl.PSpyTargetIndex]) >= 0
        pick = ctl.PSpyTargets[ctl.PSpyTargetIndex]
    endif
    int zone = DPLC:Plugin.FindZone(pick)
    DPLC:HolotapeUI.ShowMarker(ctl, DPLC:HolotapeUI.PlaceOrderMarker(ctl, DPLC:HolotapeUI.ZoneTargetPoint(ctl, zone)), DPLC:HolotapeUI.ZoneNameLocation(ctl, zone))
    return "Where our agent works at " + DPLC:Plugin.ZoneName(zone) + " is marked; he shows himself when you come."
EndFunction

string Function MarkLeader(DPLC:Controller ctl) global
    Actor leader = None
    int zone = -1
    if ctl.PSpyTargets && ctl.PSpyTargetIndex < ctl.PSpyTargets.Length
        zone = DPLC:Plugin.FindZone(ctl.PSpyTargets[ctl.PSpyTargetIndex])
        leader = LeaderOf(ctl, zone)
    endif
    int k = 0
    while !leader && ctl.PLeaderRefs && k < ctl.PLeaderRefs.Length
        if ctl.PLeaderRefs[k] && !ctl.PLeaderRefs[k].IsDead()
            leader = ctl.PLeaderRefs[k]
            zone = ctl.PLeaderZones[k]
        endif
        k += 1
    endwhile
    if !leader
        return "No leader found yet: send an agent to find one."
    endif
    DPLC:HolotapeUI.ShowMarker(ctl, leader, DPLC:HolotapeUI.ZoneNameLocation(ctl, zone))
    return leader.GetDisplayName() + ", their leader at " + DPLC:Plugin.ZoneName(zone) + ", is marked on your map."
EndFunction

Function LeaderDied(DPLC:Controller ctl, Actor akDead) global
    if !ctl.PLeaderRefs || !akDead
        return
    endif
    int at = ctl.PLeaderRefs.Find(akDead)
    if at < 0
        return
    endif
    int zone = ctl.PLeaderZones[at]
    ctl.PLeaderRefs.Remove(at)
    ctl.PLeaderZones.Remove(at)
    if ctl.PLeaderAgents && at < ctl.PLeaderAgents.Length
        ctl.PLeaderAgents.Remove(at)
    endif
    ctl.UnregisterForRemoteEvent(akDead, "OnDeath")
    if DPLC:Plugin.LeaderKilled(zone)
        Debug.Notification("Their leader at " + DPLC:Plugin.ZoneName(zone) + " is dead. They are shaken.")
    endif
EndFunction

; ---------------------------------------------------------------- our agent in a fight

; A 3D fight began for a sector where our agent waits: a real attack (assault, raid,
; their post) and he turns on them; a feint and he plays dead among them, keeping his
; cover (looted by the player, then up again).
Function AgentInBattle(DPLC:Controller ctl, int aiBattle, int aiKind) global
    Actor agent = ctl.PAgentActor
    if !agent || agent.IsDead() || ctl.PAgentZone == "" || DPLC:Plugin.BattleZoneId(aiBattle) != ctl.PAgentZone
        return
    endif
    string name = AgentNameIn(ctl, ctl.PAgentZone)
    if aiKind == ctl.BATTLE_DIVERSION
        PlayDead(ctl, agent, true)
        return
    endif
    ; Revealed: out of their faction (still our ally), into the fight on our side.
    Faction theirs = Game.GetFormFromFile(DPLC:SettlementWar.FactionFormOf(ctl, ctl.PBattle3DFaction), "Fallout4.esm") as Faction
    if theirs
        agent.RemoveFromFaction(theirs)
    endif
    agent.SetValue(Game.GetAggressionAV(), 1.0)
    ctl.POur3D.Add(agent)
    Actor[] one = new Actor[1]
    one[0] = agent
    DPLC:Battle3D.StartFighting(ctl, one, ctl.PEnemy3D)
    ctl.PAgentRevealed = agent
    ctl.PAgentRevealedName = name
    ctl.RegisterForRemoteEvent(agent, "OnDeath")
    ; no longer the agent waiting there: his cover is gone (the war sends him home after)
    ForgetAgentOf(ctl, ctl.PAgentZone)
    ctl.PAgentActor = None
    ctl.PAgentZone = ""
    if name != ""
        Debug.Notification("Agent " + name + " turns on them!")
    else
        Debug.Notification("Our agent turns on them!")
    endif
EndFunction

; The leader he stayed with keeps his marker, but no agent waits there any more.
Function ForgetAgentOf(DPLC:Controller ctl, string asZone) global
    int zone = DPLC:Plugin.FindZone(asZone)
    int k = 0
    while ctl.PLeaderZones && ctl.PLeaderAgents && k < ctl.PLeaderZones.Length && k < ctl.PLeaderAgents.Length
        if ctl.PLeaderZones[k] == zone
            ctl.PLeaderAgents[k] = ""
        endif
        k += 1
    endwhile
EndFunction

; Killed for show: what he lifted from them is on him for the player to take; abRevive:
; up again afterwards (a feint), else he slips away home (deleted with the fight's dead).
Function PlayDead(DPLC:Controller ctl, Actor akAgent, bool abRevive) global
    if !akAgent || akAgent.IsDead()
        return
    endif
    Form caps = Game.GetFormFromFile(0x0000000F, "Fallout4.esm")
    Form stim = Game.GetFormFromFile(0x00023736, "Fallout4.esm")  ; Stimpak
    if caps
        akAgent.AddItem(caps, Utility.RandomInt(25, 80), true)
    endif
    if stim
        akAgent.AddItem(stim, Utility.RandomInt(1, 2), true)
    endif
    ctl.PAgentFaking = true
    ctl.PAgentDown = akAgent
    ctl.PAgentDownRevive = abRevive
    akAgent.Kill()
    Debug.Notification("Our agent goes down, playing dead. Search him for what he lifted from them.")
EndFunction

; Each tick while he lies there: true while it is handled here (CheckDisguisedAgent waits).
bool Function CheckPlayingDead(DPLC:Controller ctl, Actor akPlayer) global
    Actor down = ctl.PAgentDown
    if !down
        return false
    endif
    if ctl.PBattle3DId != 0
        return true  ; still fighting round him
    endif
    if !ctl.PAgentDownRevive
        ctl.PAgentDown = None  ; going home: his body goes with the fight's dead
        ctl.PAgentFaking = false
        return false
    endif
    Form caps = Game.GetFormFromFile(0x0000000F, "Fallout4.esm")
    bool looted = caps && down.GetItemCount(caps) == 0
    if looted || akPlayer.GetDistance(down) > 1500.0
        down.Resurrect()
        Faction ally = Game.GetFormFromFile(ctl.PLAYER_ALLY_FACTION, "Fallout4.esm") as Faction
        Faction minutemen = Game.GetFormFromFile(ctl.MINUTEMEN_FACTION, "Fallout4.esm") as Faction
        if ally
            down.AddToFaction(ally)
        endif
        if minutemen
            down.AddToFaction(minutemen)
        endif
        down.SetValue(Game.GetAggressionAV(), 0.0)
        down.StopCombat()
        down.StartSneaking()
        ctl.PAgentDown = None
        ctl.PAgentFaking = false
        if akPlayer.GetDistance(down) <= 1500.0
            Debug.Notification("Our agent gets up and slips back among them.")
        endif
    endif
    return true
EndFunction

; Our agent died (Controller OnDeath): for real unless he is playing dead.
Function AgentDied(DPLC:Controller ctl, Actor akDead) global
    if !akDead || ctl.PAgentFaking
        return
    endif
    if akDead == ctl.PAgentRevealed
        ctl.UnregisterForRemoteEvent(akDead, "OnDeath")
        string name = ctl.PAgentRevealedName
        ctl.PAgentRevealed = None
        ctl.PAgentRevealedName = ""
        if name != "" && DPLC:Plugin.AgentFell(name)
            Debug.Notification("Agent " + name + " has fallen.")
        endif
    endif
EndFunction

; Our side broke while our agent fights with it: he drops, plays dead, and slips home.
Function AgentWhenBroken(DPLC:Controller ctl) global
    Actor agent = ctl.PAgentRevealed
    if agent && ctl.POur3DBroken && !agent.IsDead() && !ctl.PAgentDown
        ctl.PAgentRevealed = None
        ctl.UnregisterForRemoteEvent(agent, "OnDeath")
        PlayDead(ctl, agent, false)
    endif
EndFunction

; ---------------------------------------------------------------- our relief in 3D

; Relief reached a convoy the player is fighting for: our men come in from behind the
; convoy, away from the attackers' side.
Function OnOurRelief(DPLC:Controller ctl, int i) global
    Debug.Notification(DPLC:Plugin.EventNote(i))
    if !DPLC:Plugin.EventFlag(i)
        return
    endif
    int caravan = DPLC:Plugin.EventCaravan(i)
    if caravan <= 0 || caravan != ctl.PActiveSOS || !ctl.PSOSMarker || !ctl.PActiveSOSEngaged
        return
    endif
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    int count = Math.Ceiling(DPLC:Plugin.EventOurs(i))
    if count > 6
        count = 6
    endif
    float side = DPLC:MoraleAndCrowd.SideOfHome(ctl, ctl.PSOSMarker, ctl.PActiveSOSFaction) + 180.0
    Actor[] men = new Actor[0]
    int k = 0
    while soldier && k < count
        Actor man = ctl.PSOSMarker.PlaceActorAtMe(soldier)
        if man
            float d = Utility.RandomFloat(1600.0, 2200.0)
            float a = side + Utility.RandomFloat(-25.0, 25.0)
            man.MoveTo(ctl.PSOSMarker, d * Math.Sin(a), d * Math.Cos(a), 0.0)
            DPLC:Ground.Settle(man)
            men.Add(man)
            ctl.PSpawnedConvoy.Add(man)  ; taken away with the convoy's people
        endif
        k += 1
    endwhile
    if men.Length > 0
        DPLC:Battle3D.StartFighting(ctl, men, ctl.PSpawnedAttackers)
    endif
EndFunction

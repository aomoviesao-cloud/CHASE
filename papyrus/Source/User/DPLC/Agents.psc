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
        return "The agent walks there from the Castle, finds who leads the sector and stays there: go to the agent to learn where the leader is, or mark the leader from here. Deal with the leader yourself: that death weakens the sector."
    endif
    return "Look for their spies among our settlers: fewer of our plans leak."
EndFunction

Function RefreshTargets(DPLC:Controller ctl) global
    int mission = ctl.PSpyMissionNow
    if mission == 2
        ctl.PSpyTargets = DPLC:Plugin.OrderTargets(ctl.ORDER_LIBERATE, ctl.PMapX, ctl.PMapY)
        ctl.PSpyTargetPage = 0
    elseif mission == 5
        ctl.PSpyTargets = new string[0]
        ctl.PSpyTargetPage = 0
    else
        ctl.PSpyTargets = DPLC:Plugin.SpyTargetsFor(mission, ctl.PSpyTargetPage)
        if ctl.PSpyTargets.Length == 0 && ctl.PSpyTargetPage > 0
            ctl.PSpyTargetPage = 0
            ctl.PSpyTargets = DPLC:Plugin.SpyTargetsFor(mission)
        endif
    endif
    if ctl.PSpyTargetIndex >= ctl.PSpyTargets.Length || ctl.PSpyTargetIndex < 0
        ctl.PSpyTargetIndex = 0
    endif
EndFunction

bool Function CanPageTargets(DPLC:Controller ctl) global
    return ctl.PSpyTargetPage > 0 || ctl.PSpyTargets.Length == 96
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
    ; The list: our agents out (pick one, then H: strike or stay hidden), then every named
    ; soldier free to go (pick one to send; seen 2026-11-22: only "5 free" was listed and
    ; nobody could be picked)
    string[] out = DPLC:Plugin.SpyAgentRows()
    int jobs = out.Length - 1  ; its last row counts the free ones
    if jobs < 0
        jobs = 0
    endif
    string[] agents = new string[0]
    int r = 0
    while r < jobs
        agents.Add(out[r])
        r += 1
    endwhile
    ctl.PSpyAgentPick = DPLC:Soldiers.StillFree(ctl.PSpyAgentPick)
    int[] free = DPLC:Plugin.FreeSoldierIds()
    int f = 0
    while f < free.Length && agents.Length < 40
        string mark = "Send "
        if free[f] == ctl.PSpyAgentPick
            mark = "> Send "
        endif
        string line = mark + DPLC:Plugin.SoldierName(free[f])
        if ready
            float c = DPLC:Plugin.SpyChanceFor(mission, free[f])
            if c >= 0.0
                line += " (" + ((c * 100.0) as int) + "%)"
            endif
        endif
        agents.Add(line)
        f += 1
    endwhile
    ctl.PSpyJobCount = jobs
    int agentPick = -1
    if ctl.PSpyAgentRow >= 0 && ctl.PSpyAgentRow < jobs
        agentPick = ctl.PSpyAgentRow
    elseif ctl.PSpyAgentPick > 0 && free.Find(ctl.PSpyAgentPick) >= 0
        agentPick = jobs + free.Find(ctl.PSpyAgentPick)
    endif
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
        ctl.PSpyAgentPick = DPLC:Soldiers.StillFree(ctl.PSpyAgentPick)
        float chance = DPLC:Plugin.SpyChanceNow(mission)
        if ctl.PSpyAgentPick > 0
            info += "Agent: " + DPLC:Plugin.SoldierName(ctl.PSpyAgentPick) + "\n"
            chance = DPLC:Plugin.SpyChanceFor(mission, ctl.PSpyAgentPick)
        else
            info += "Agent: the best free one (N picks one by name)\n"
        endif
        if chance < 0.0
            info += "No named soldier free to go.\n"
        else
            float walk = 0.0
            if mission != 2 && mission != 5 && ctl.PSpyTargetIndex < ctl.PSpyTargets.Length
                walk = DPLC:Plugin.SpyTravelHours(ctl.PSpyTargets[ctl.PSpyTargetIndex])
            endif
            info += "Chance: about " + ((chance * 100.0) as int) + "%.\n"
            if walk >= 0.5
                info += "On foot from the Castle: there in about " + (Math.Ceiling(walk) as int) + " h, then about a day's work.\n"
            else
                info += "Back in about a day.\n"
            endif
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
    info += "\n\nWhen we attack an agent's sector, the agent strikes (turns on them, cover gone) or stays hidden (no help in the fight, still there after it). Pick the agent in the list, then H, to change it. In a feint the agent always works on them from inside."
    if ctl.PWindowNote != ""
        info += "\n\n" + ctl.PWindowNote
    endif
    string[] b = new string[0]
    b.Add("Enter|X|Send the agent")
    b.Add("F|Y|Find our agent")
    b.Add("L|Select|Mark their leader")
    b.Add("H|R3|Strike / Stay hidden")
    b.Add("N|L3|Agent: next")
    if ctl.PAgentMarkerOn
        b.Add("M|R2|Agent marker: On")
    else
        b.Add("M|R2|Agent marker: Off")
    endif
    if ready && CanPageTargets(ctl)
        b.Add("E|R1|Next targets")
    endif
    b.Add("Tab|B|Close")
    DPLC:CommandWindow.WindowShow(ctl, "C.H.A.S.E. Agents", info, "Mission", missions, ids.Find(mission), "Target", targets, pick, "Agents", agents, agentPick, b)
EndFunction

string Function SendAgent(DPLC:Controller ctl) global
    if !DPLC:Plugin.SpiesReady()
        return "Agents work from The Castle: take it first."
    endif
    RefreshTargets(ctl)
    string target = ""
    if ctl.PSpyMissionNow != 5
        if ctl.PSpyTargets.Length == 0
            return "No target for this mission."
        endif
        target = ctl.PSpyTargets[ctl.PSpyTargetIndex]
    endif
    int sent = DPLC:Plugin.SendSpyBy(ctl.PSpyMissionNow, target, DPLC:Soldiers.StillFree(ctl.PSpyAgentPick))
    if sent > 0
        ctl.PSpyAgentPick = 0
        return DPLC:Plugin.SoldierName(sent) + " is on the way."
    endif
    return "Refused: no named soldier free, or not a target for this mission."
EndFunction

; Strike / Stay hidden for the agent picked in the list (the first one if none is picked).
string Function ToggleHidden(DPLC:Controller ctl) global
    string[] rows = DPLC:Plugin.SpyAgentRows()
    if rows.Length <= 1
        return "None of our agents is out."
    endif
    int row = ctl.PSpyAgentRow
    if row < 0 || row >= rows.Length - 1
        return "Pick one of our agents out in the list first."
    endif
    int now = DPLC:Plugin.ToggleSpyHidden(row)
    if now < 0
        return "That agent is not in an enemy sector."
    endif
    ctl.PSpyAgentRow = row
    string who = DPLC:Plugin.SpyJobName(row)
    if who == ""
        who = "The agent"
    endif
    if now == 1
        return who + " stays hidden when we attack that sector."
    endif
    return who + " turns on them when we attack that sector."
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
    ; 2026-12-04 (testers: "the convoy help page is confusing"): the facts first, one per row,
    ; and the men set to what the war advises when the target or the source changes.
    string info = "RELIEF\n"
    int pick = -1
    if ctl.PReliefTargets.Length == 0
        info += "Nothing of this kind is under attack that we know of.\n"
    else
        pick = ctl.PReliefTargetIndex
        string target = ctl.PReliefTargets[pick]
        float[] adv = DPLC:Plugin.ReliefAdvice(kind, target, from, -1.0)
        string route = DPLC:Plugin.ReliefWhere(kind, target, 0)
        string attacker = DPLC:Plugin.ReliefWhere(kind, target, 1)
        string adviceKey = kind + "|" + target + "|" + from
        if adv.Length >= 8 && adv[0] > 0.5 && ctl.PReliefAdviceKey != adviceKey
            ctl.PReliefAdviceKey = adviceKey
            ctl.PReliefMen = adv[6] as int  ; what the war advises, until he changes it
        endif
        if kind == 0 && route != ""
            info += "Route: " + route + "\n"
        else
            info += "To: " + targetNames[pick] + "\n"
        endif
        if attacker != ""
            info += "Attacked by: " + attacker + "\n"
        endif
        if adv.Length >= 8 && adv[0] > 0.5
            if adv[1] < 0.0
                info += "Holds out: fighting now\n"
            else
                info += "Holds out: " + Tenths(adv[1]) + " h\n"
            endif
            info += "Alone: " + Pct(adv[2]) + " to hold\n"
            string when = Tenths(adv[4]) + " h"
            if adv[5] > 0.5
                when += " (in time)"
            else
                when += " (TOO LATE)"
            endif
            info += "From: " + sourceNames[ctl.PReliefSourceIndex] + " (" + (adv[3] as int) + " men)\n"
            info += "There in: " + when + "\n"
            info += "Men: " + ctl.PReliefMen + " (advised " + (adv[6] as int) + ")\n"
            float[] mine = DPLC:Plugin.ReliefAdvice(kind, target, from, ctl.PReliefMen as float)
            if mine.Length >= 8
                info += "With them: " + Pct(mine[7]) + " to hold\n"
            endif
        endif
        ctl.PReliefOfficer = DPLC:Soldiers.StillFree(ctl.PReliefOfficer)
        if ctl.PReliefOfficer > 0
            info += "Officer: " + DPLC:Plugin.SoldierName(ctl.PReliefOfficer) + "\n"
        endif
        info += "\nEnemy ground on the way costs men."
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
    b.Add("O|R3|Officer: next")
    b.Add("Tab|B|Close")
    DPLC:CommandWindow.WindowShow(ctl, "C.H.A.S.E. Relief", info, "Help", ReliefKindNames(), kind, "Target", targetNames, pick, "From", sourceNames, ctl.PReliefSourceIndex, b)
EndFunction

string Function Tenths(float afValue) global
    int t = Math.Floor(afValue * 10.0 + 0.5)
    return (t / 10) + "." + (t % 10)
EndFunction

string Function Pct(float afChance) global
    return (Math.Floor(afChance * 100.0 + 0.5) as int) + "%"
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
    int officer = DPLC:Soldiers.StillFree(ctl.PReliefOfficer)
    if DPLC:Plugin.SendReliefWith(ctl.PReliefKind, target, ctl.PReliefMen as float, from, officer) > 0
        ctl.PReliefOfficer = 0
        if officer > 0
            return ctl.PReliefMen + " men are on their way, led by " + DPLC:Plugin.SoldierName(officer) + "."
        endif
        return ctl.PReliefMen + " men are on their way."
    endif
    float[] adv = DPLC:Plugin.ReliefAdvice(ctl.PReliefKind, target, from, ctl.PReliefMen as float)
    if adv.Length >= 8 && adv[0] > 0.5
        if adv[3] < 1.0
            return "Refused: no men to spare at " + ReliefSourceName(ctl, from) + "."
        elseif adv[5] < 0.5
            return "Refused: they would take " + Tenths(adv[4]) + " h, the fight is settled in " + Tenths(adv[1]) + " h. Send from nearer."
        endif
    endif
    return "Refused: that fight is over, or the men are busy."
EndFunction

; ---------------------------------------------------------------- rows and buttons

Function Row(DPLC:Controller ctl, int aiList, int aiIndex) global
    if ctl.PWindowScreen == ctl.WINDOW_AGENTS
        int[] ids = MissionIds()
        if aiList == 1 && aiIndex >= 0 && aiIndex < ids.Length
            ctl.PSpyMissionNow = ids[aiIndex]
            ctl.PSpyTargetPage = 0
            ctl.PSpyTargetIndex = 0
        elseif aiList == 2 && aiIndex >= 0
            ctl.PSpyTargetIndex = aiIndex
            ; our agent already in that sector: picked at once (H changes strike / stay hidden)
            if aiIndex < ctl.PSpyTargets.Length
                int there = DPLC:Plugin.SpyJobRowIn(ctl.PSpyTargets[aiIndex])
                if there >= 0
                    ctl.PSpyAgentRow = there
                    ctl.PWindowNote = DPLC:Plugin.SpyJobName(there) + " is already there. H: strike or stay hidden when we attack."
                endif
            endif
        elseif aiList == 3 && aiIndex >= 0
            if aiIndex < ctl.PSpyJobCount
                ctl.PSpyAgentRow = aiIndex  ; an agent out: H changes strike / stay hidden
            else
                int[] free = DPLC:Plugin.FreeSoldierIds()
                int k = aiIndex - ctl.PSpyJobCount
                if k >= 0 && k < free.Length
                    ctl.PSpyAgentPick = free[k]  ; the one to send
                    ctl.PSpyAgentRow = -1
                endif
            endif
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
        elseif aiIndex == 3
            note = ToggleHidden(ctl)
        elseif aiIndex == 4
            ctl.PSpyAgentPick = DPLC:Soldiers.NextFree(ctl.PSpyAgentPick)
            if ctl.PSpyAgentPick > 0
                note = "Agent: " + DPLC:Plugin.SoldierName(ctl.PSpyAgentPick) + "."
            else
                note = "Agent: the best free one."
            endif
        elseif aiIndex == 5
            DPLC:AmbientWorld3D.SetAgentMarkerOn(ctl, !ctl.PAgentMarkerOn)
            if ctl.PAgentMarkerOn
                note = "A marker shows our agent while you are near the sector."
            else
                note = "No marker on our agent (F still finds him)."
            endif
        elseif aiIndex == 6 && DPLC:Plugin.SpiesReady() && CanPageTargets(ctl)
            if ctl.PSpyTargets.Length == 96
                ctl.PSpyTargetPage += 1
            else
                ctl.PSpyTargetPage = 0
            endif
            ctl.PSpyTargetIndex = 0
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
        elseif aiIndex == 4
            ctl.PReliefOfficer = DPLC:Soldiers.NextFree(ctl.PReliefOfficer)
            if ctl.PReliefOfficer > 0
                note = "Officer: " + DPLC:Plugin.SoldierName(ctl.PReliefOfficer) + "."
            else
                note = "No named soldier leads them."
            endif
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
        Debug.Notification("Our agent found no leader alive at " + place + " and comes home.")
        DPLC:Plugin.RecallAgent(zone)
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
        ; his own marker (objective 60), not the shared target marker: it goes with him
        ; when his body is put away, so nothing is left behind on the map
        DPLC:AmbientWorld3D.AgentMarker(ctl, ctl.PAgentActor)
        ctl.SetObjectiveDisplayed(ctl.AGENT_OBJECTIVE, true)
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
    return "Where our agent works at " + DPLC:Plugin.ZoneName(zone) + " is marked; the agent shows up when you come."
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

; A 3D fight began for a sector where our agent waits. A feint: he works on them from
; inside (the war counts it; he reports after) and stays where he is, out of the fight.
; A real attack (assault, raid, their post): he turns on them, unless told in the Agents
; tab to stay hidden; then he keeps his cover and stays out of it.
Function AgentInBattle(DPLC:Controller ctl, int aiBattle, int aiKind) global
    Actor agent = ctl.PAgentActor
    if !agent || agent.IsDead() || ctl.PAgentZone == "" || DPLC:Plugin.BattleZoneId(aiBattle) != ctl.PAgentZone
        return
    endif
    string name = AgentNameIn(ctl, ctl.PAgentZone)
    if aiKind == ctl.BATTLE_DIVERSION
        Debug.Notification("Our agent stays out of it and works on them from inside.")
        return
    endif
    if DPLC:Plugin.SpyHiddenIn(ctl.PAgentZone)
        Debug.Notification("Our agent stays hidden among them.")
        return
    endif
    ; Revealed: detach from the disguised stash, stand up, leave their faction, and join our side.
    DPLC:Plugin.SetLinkedRefNative(agent, None)
    DPLC:AmbientWorld3D.AgentMarker(ctl, None)  ; off his waiting package: he fights now
    DPLC:Plugin.SetLinkedRefNative(agent, None)
    DPLC:AmbientWorld3D.DetachBody(ctl, agent)
    DPLC:AmbientWorld3D.ApplyAgentName(agent, name)
    if agent.IsSneaking()
        agent.StartSneaking()
    endif
    Faction theirs = Game.GetFormFromFile(DPLC:SettlementWar.FactionFormOf(ctl, ctl.PBattle3DFaction), "Fallout4.esm") as Faction
    if theirs
        agent.RemoveFromFaction(theirs)
    endif
    agent.SetValue(Game.GetAggressionAV(), 1.0)
    agent.SetValue(Game.GetConfidenceAV(), 3.0)
    agent.IgnoreFriendlyHits(true)
    DPLC:Plugin.RegisterAgent3D(agent, name, ctl.PAgentZone)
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

; Our agent who turned on them died (Controller OnDeath): the named soldier is dead. If
; our side breaks he runs with our men (BreakGroup) and goes with them when the fight is
; cleared away; the war brings him home (or he is caught on the way).
Function AgentDied(DPLC:Controller ctl, Actor akDead) global
    if !akDead
        return
    endif
    if akDead == ctl.PAgentRevealed
        DPLC:Plugin.UnregisterAgent3D(akDead)
        ctl.UnregisterForRemoteEvent(akDead, "OnDeath")
        string name = ctl.PAgentRevealedName
        ctl.PAgentRevealed = None
        ctl.PAgentRevealedName = ""
        if name != "" && DPLC:Plugin.AgentFell(name)
            Debug.Notification("Agent " + name + " has fallen.")
        endif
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
    if caravan > 0 && caravan == ctl.PActiveSOS && ctl.PSOSMarker && ctl.PActiveSOSEngaged
        ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
        int count = Math.Ceiling(DPLC:Plugin.EventOurs(i))
        if count > 6
            count = 6
        endif
        float side = DPLC:MoraleAndCrowd.SideOfHome(ctl, ctl.PSOSMarker, ctl.PActiveSOSFaction) + 180.0
        float[] spots = new float[0]
        float sx = ctl.PSOSMarker.GetPositionX()
        float sy = ctl.PSOSMarker.GetPositionY()
        float sz = ctl.PSOSMarker.GetPositionZ()
        int k = 0
        while k < count
            float d = Utility.RandomFloat(1600.0, 2200.0)
            float a = side + Utility.RandomFloat(-25.0, 25.0)
            DPLC:Ground.AddSpot(spots, sx + d * Math.Sin(a), sy + d * Math.Cos(a), sz, a + 180.0)
            k += 1
        endwhile
        Actor[] men = DPLC:Ground.SpawnMen(soldier, spots, ctl.PSOSMarker)
        if ctl.PSpawnedConvoy == None
            ctl.PSpawnedConvoy = new Actor[0]
        endif
        k = 0
        while k < men.Length
            ctl.PSpawnedConvoy.Add(men[k])  ; taken away with the convoy's people
            k += 1
        endwhile
        if men.Length > 0
            DPLC:Battle3D.StartFighting(ctl, men, ctl.PSpawnedAttackers)
        endif
        return
    endif
    ; Settlement defense 3D relief
    string node = DPLC:Plugin.EventNodeId(i)
    if node != "" && node == ctl.PDefendNode && ctl.PDefendEngaged
        SettlementRelief3D(ctl, node, DPLC:Plugin.EventOurs(i))
        return
    endif
    ; Active sector battle 3D relief
    ActiveBattleRelief(ctl, i)
EndFunction

; Our men coming in to a settlement the player defends in 3D (relief, or reinforcements sent
; from the Battles tab): up to six, from the side away from the enemy's home.
Function SettlementRelief3D(DPLC:Controller ctl, string node, float afMen) global
        ObjectReference workshop = DPLC:WorldData.NodeRef(ctl, node)
        ActorBase defSoldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
        if workshop && defSoldier
            int defCount = Math.Ceiling(afMen)
            if defCount > 6
                defCount = 6
            elseif defCount < 1
                defCount = 1
            endif
            string defEnemy = DPLC:Plugin.SettlementEnemy(node)
            float defSide = DPLC:MoraleAndCrowd.SideOfHome(ctl, workshop, defEnemy) + 180.0
            if ctl.PDefendAllies == None
                ctl.PDefendAllies = new Actor[0]
            endif
            Actor[] allies = ctl.PDefendAllies
            float wx = workshop.GetPositionX()
            float wy = workshop.GetPositionY()
            float wz = workshop.GetPositionZ()
            float[] defSpots = new float[0]
            int m = 0
            while m < defCount
                float dd = Utility.RandomFloat(1600.0, 2200.0)
                float da = defSide + Utility.RandomFloat(-25.0, 25.0)
                DPLC:Ground.AddSpot(defSpots, wx + dd * Math.Sin(da), wy + dd * Math.Cos(da), wz, da + 180.0)
                m += 1
            endwhile
            Actor[] defMen = DPLC:Ground.SpawnMen(defSoldier, defSpots, workshop)
            if defMen.Length > 0  ; named first: a named one takes a man's place in defMen
                DPLC:AmbientWorld3D.AssignNamedSoldiers(defMen, -1, node, ctl.PDefendBattle, 2)
            endif
            m = 0
            while m < defMen.Length
                if allies.Length < 24
                    allies.Add(defMen[m])
                endif
                m += 1
            endwhile
            if defMen.Length > 0
                if ctl.PDefendAttackers && ctl.PDefendAttackers.Length > 0
                    DPLC:Battle3D.StartFighting(ctl, defMen, ctl.PDefendAttackers)
                endif
            endif
        endif
EndFunction

Function ActiveBattleRelief(DPLC:Controller ctl, int i) global
    int zone = DPLC:Plugin.EventZone(i)
    int bId = DPLC:Plugin.EventBattle(i)
    if ctl.PBattle3DId > 0 && ((bId > 0 && bId == ctl.PBattle3DId) || (zone >= 0 && DPLC:Plugin.BattleZone(ctl.PBattle3DId) == zone))
        DPLC:Battle3D.Reinforce3DNow(ctl, DPLC:Plugin.EventOurs(i))
    endif
EndFunction

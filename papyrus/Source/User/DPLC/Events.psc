Scriptname DPLC:Events Hidden
{Modular helper extracted from DPLC:Controller.}

; A notification as Debug.Notification shows it, without the script waiting for a frame:
; the DLL shows it on the next one (seen 2026-11-27: five convoys raided and a settlement
; occupied in one tick took a second, a frame for every notice).
Function Note(string asText) global
    if !DPLC:Plugin.NotifyQueued(asText)
        Debug.Notification(asText)
    endif
EndFunction

Function ProcessEvents(DPLC:Controller ctl) global
    ctl.PSiteNotes = 0
    int count = DPLC:Plugin.EventCount()
    int i = 0
    while i < count
        int type = DPLC:Plugin.EventType(i)
        while i < count && (type == 0 || type >= ctl.EVENT_LOG_ONLY_FROM)  ; departures, log-only ones
            i += 1
            if i < count
                type = DPLC:Plugin.EventType(i)
            endif
        endwhile
        if i >= count
            DPLC:Plugin.ClearEvents(count)
            return
        endif
        float startedAt = Utility.GetCurrentRealTime()
        int convoy = DPLC:Plugin.EventCaravan(i)
        if type == ctl.EVENT_AMBUSH || type == ctl.EVENT_ZONE_ATTACKED || type == ctl.EVENT_SETTLEMENT_ATTACKED || type == ctl.EVENT_BATTLE_STARTED || type == ctl.EVENT_ENEMY_RELIEF || type == ctl.EVENT_SOLDIER_FELL
            bool urgent = type == ctl.EVENT_AMBUSH || type == ctl.EVENT_SETTLEMENT_ATTACKED || type == ctl.EVENT_ZONE_ATTACKED || type == ctl.EVENT_SOLDIER_FELL
            RadioCue(ctl, urgent)
        endif
        if type == ctl.EVENT_ZONE_ATTACKED || type == ctl.EVENT_SETTLEMENT_ATTACKED || type == ctl.EVENT_OUR_RELIEF
            TryEventFlare(ctl, i, type)
        endif
        if type == ctl.EVENT_AMBUSH
            if EndsInBatch(ctl, i, convoy, count)
                ; Started and over within this tick (sleeping, waiting, catching up
                ; after a load): report it, but do not flash the objective on and off.
                Note(DPLC:Plugin.EventMessage(i))
            else
                OnAmbush(ctl, i, convoy)
            endif
        elseif type == ctl.EVENT_REPELLED
            if DPLC:Plugin.EventMarch(i)
                Note("Army #" + convoy + " beat off the attack and marches on.")
            elseif DPLC:Plugin.EventFlag(i)
                Note("Convoy #" + convoy + " beat off the attack, but its Brahmin is dead. The cargo lies on the road.")
                ReturnSettlers(ctl, convoy, false)
                ctl.DropTransit(convoy)
            else
                Note("Convoy #" + convoy + " repelled the attack and is moving again.")
            endif
            if convoy == ctl.PActiveSOS
                FireFlare(ctl, ctl.GreenFlareExplosion)
                ClearSOS(ctl, true)
            endif
        elseif type == ctl.EVENT_RAIDED
            string who = DPLC:Plugin.EventFaction(i)
            if DPLC:Plugin.EventMarch(i)
                Note("Army #" + convoy + " was beaten on the march by the " + who + ".")
            elseif DPLC:Plugin.EventNodeId(i) == ""  ; creatures carry nothing off
                Note("Convoy #" + convoy + " was overrun by " + who + ". The cargo lies on the road.")
            else
                Note("Convoy #" + convoy + " was overrun. The " + who + " took the cargo.")
            endif
            if DPLC:Plugin.EventFlag(i)
                Note("Convoy #" + convoy + "'s escort broke and ran.")
            endif
            ReturnSettlers(ctl, convoy, true)
            ctl.DropTransit(convoy)
            if convoy == ctl.PActiveSOS
                ClearSOS(ctl, false)
            endif
        elseif type == ctl.EVENT_DELIVERED
            ReturnSettlers(ctl, convoy, false)
            string destNode = DPLC:Plugin.EventNodeId(i)
            if !ctl.DeliverTransit(convoy, destNode)
                DPLC:WorldData.GiveToNode(ctl, destNode, DPLC:WorldData.FormsOf(ctl, DPLC:Plugin.EventItemIDs(i)), DPLC:Plugin.EventCounts(i))
            endif
            Note("Convoy #" + convoy + " delivered to " + DPLC:Plugin.NodeName(destNode) + ".")
        elseif type == ctl.EVENT_CANCELLED
            ReturnSettlers(ctl, convoy, false)
            string origNode = DPLC:Plugin.EventNodeId(i)
            if !ctl.DeliverTransit(convoy, origNode)
                DPLC:WorldData.GiveToNode(ctl, origNode, DPLC:WorldData.FormsOf(ctl, DPLC:Plugin.EventItemIDs(i)), DPLC:Plugin.EventCounts(i))
            endif
            Note("Convoy #" + convoy + " returned its cargo.")
        elseif type >= ctl.EVENT_ZONE_TAKEN && type <= ctl.EVENT_COMMANDER_WOUNDED
            DPLC:SettlementWar.OnWarEvent(ctl, i, type)
        elseif type >= ctl.EVENT_SETTLEMENT_ATTACKED && type <= ctl.EVENT_UPRISING_CRUSHED
            DPLC:SettlementWar.OnSettlementEvent(ctl, i, type)
        elseif type == ctl.EVENT_ARTILLERY_FIRED
            DPLC:SettlementWar.OnArtilleryFired(ctl, i)
        elseif type == ctl.EVENT_CHECKPOINT_MOTHBALLED
            Note("Roads quiet: " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " post unmanned.")
        elseif type == ctl.EVENT_CHECKPOINT_REMANNED
            Note("Enemy back: " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " post manned again.")
        elseif type == ctl.EVENT_CHECKPOINT_BUILDING
            Note("Convoy #" + convoy + " is building the checkpoint at " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + ".")
        elseif type == ctl.EVENT_CHECKPOINT_BUILT
            Note("Checkpoint at " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " is ready.")
        elseif type >= ctl.EVENT_ENEMY_POST_BUILT && type <= ctl.EVENT_DIVERSION_DRAWN
            DPLC:SettlementWar.OnPostEvent(ctl, i, type)
        elseif type == ctl.EVENT_ZONE_REINFESTED
            Note(DPLC:Plugin.ZoneName(DPLC:Plugin.EventZone(i)) + ": the " + DPLC:Plugin.EventFaction(i) + " are back.")
        elseif type == ctl.EVENT_SITE_TAKEN || type == ctl.EVENT_ENCIRCLEMENT
            Note(DPLC:Plugin.EventNote(i))
        elseif type == ctl.EVENT_LEADER_FOUND
            DPLC:Agents.OnLeaderFound(ctl, i)
        elseif type == ctl.EVENT_OUR_RELIEF
            DPLC:Agents.OnOurRelief(ctl, i)
        elseif type == ctl.EVENT_ENEMY_REGROUP  ; survivors of a sector they lost gather to plan (2026-11-22)
            Note(DPLC:Plugin.EventNote(i))
        elseif type == ctl.EVENT_POST_MANNED  ; a post we took empty (2026-11-24)
            Note("Our men reached " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + ". The post is held.")
        elseif type == ctl.EVENT_POST_RETAKEN
            Note("Nobody of ours reached " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " in time: the " + DPLC:Plugin.EventFaction(i) + " took it back.")
        elseif type >= ctl.EVENT_SOLDIER_PROMOTED && type <= ctl.EVENT_SITE_LOST
            DPLC:SettlementWar.OnWar2Event(ctl, i, type)
        elseif type == ctl.EVENT_MARCH_ARRIVED
            string place = DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i))
            if DPLC:Plugin.EventBattle(i) > 0
                Note("Army #" + convoy + " reached " + place + ". Battle #" + DPLC:Plugin.EventBattle(i) + " begins.")
            elseif DPLC:Plugin.EventFlag(i)
                Note("Army #" + convoy + " reached " + place + ". Nobody there: the men hold it.")
            else
                Note("Army #" + convoy + " reached " + place + ": nothing left to fight. The men go home.")
            endif
            DPLC:HolotapeUI.HoloClearMarker(ctl)
            if convoy == ctl.PVisibleMarch
                ; Seen in game 2026-11-08 (Kendall): the column vanished on arrival, in
                ; the middle of a fight. It now joins the 3D battle (StartBattle3D).
                DPLC:AmbientWorld3D.MarchersOffPackage(ctl, ctl.PMarchers)
                ctl.PHandOver = ctl.PMarchers
                ctl.PMarchers = new Actor[0]
                ctl.PVisibleMarch = 0
                ctl.PMarchWaypoints = new float[0]
                ctl.PMarchWaypointIndex = 0
            endif
        endif
        float took = Utility.GetCurrentRealTime() - startedAt
        if took > 0.5  ; seen 2026-11-27: four ambushes in one tick took 6.9 s, which one unknown
            DPLC:Plugin.NoteDiagnostic("Slow event: type " + type + ", convoy " + convoy + ", " + ((took * 1000.0) as int) + " ms")
        endif
        i += 1
    endwhile
    if count > 0
        DPLC:Plugin.ClearEvents(count)
    endif
EndFunction

bool Function EndsInBatch(DPLC:Controller ctl, int aiFrom, int aiConvoy, int aiCount) global
    int j = aiFrom + 1
    while j < aiCount
        int type = DPLC:Plugin.EventType(j)
        if (type == ctl.EVENT_REPELLED || type == ctl.EVENT_RAIDED) && DPLC:Plugin.EventCaravan(j) == aiConvoy
            return true
        endif
        j += 1
    endwhile
    return false
EndFunction

Function OnAmbush(DPLC:Controller ctl, int i, int aiConvoy) global
    float[] pos = DPLC:Plugin.EventPosition(i)
    if pos.Length < 3
        return
    endif
    if ctl.PActiveSOS != 0 && ctl.PActiveSOSEngaged
        ; The player is already fighting another ambush: just report this one.
        Note(DPLC:Plugin.EventMessage(i))
        return
    endif
    ; SetPosition never changes cells, so first bring the marker into the Commonwealth
    ; next to a persistent vanilla reference (placing it there the first time).
    ObjectReference anchor = Game.GetFormFromFile(ctl.WorldAnchorID, "Fallout4.esm") as ObjectReference
    if !anchor
        Debug.Trace("DPLC: world anchor not found; SOS marker not placed")
        Note(DPLC:Plugin.EventMessage(i))
        return
    endif

    CleanupSpawns(ctl)
    ctl.PActiveSOS = aiConvoy
    ctl.PActiveSOSFaction = DPLC:Plugin.EventFaction(i)
    ctl.PActiveSOSGlowing = DPLC:Plugin.EventFlag(i)
    ctl.PActiveSOSMarch = DPLC:Plugin.EventMarch(i)
    if ctl.PActiveSOSGlowing
        Note("Convoy #" + aiConvoy + ": a Glowing One is with them!")
    endif
    ctl.PActiveSOSEngaged = false

    if ctl.PSOSMarker
        ctl.PSOSMarker.MoveTo(anchor)
    else
        ctl.PSOSMarker = anchor.PlaceAtMe(ctl.XMarkerHeading, 1, true)
    endif
    ; Its height from the real ground (ground.json, along the roads too), not the height
    ; between two road nodes (seen 2026-11-21: the SOS marker stood under the ground until
    ; the player came); the navmesh puts it right once the place is loaded (SpawnFight).
    float z = pos[2]
    if pos.Length < 4 || pos[3] == 0.0
        float g = DPLC:Plugin.GroundAt(pos[0], pos[1], pos[2] + 300.0)
        if g > -999998.0
            z = g
        endif
    endif
    ctl.PSOSMarker.SetPosition(pos[0], pos[1], z)
    ctl.SOSAlias.ForceRefTo(ctl.PSOSMarker)
    ctl.SetObjectiveDisplayed(ctl.SOS_OBJECTIVE, true, true)

    ; The caravan holds long enough for the player to run there (scaled by escort
    ; strength). Indoors the distance is unknown and the plugin uses a default.
    Actor player = DPLC:WorldData.Me(ctl)
    float distance = -1.0
    if player.GetWorldSpace() == ctl.PSOSMarker.GetWorldSpace()
        distance = player.GetDistance(ctl.PSOSMarker)
    endif
    float timescale = 20.0
    GlobalVariable ts = Game.GetFormFromFile(ctl.TimeScaleID, "Fallout4.esm") as GlobalVariable
    if ts
        timescale = ts.GetValue()
    endif
    DPLC:Plugin.SetSOSDistance(aiConvoy, distance, timescale)

    if ctl.RadioSOSSound
        ctl.RadioSOSSound.Play(DPLC:WorldData.Me(ctl))
    endif
    if UI.IsMenuOpen(ctl.WINDOW_MENU)
        DPLC:SettlementWar.QueueBox(ctl, DPLC:Plugin.EventMessage(i))
        DPLC:CommandWindow.WindowToast(ctl, "Convoy #" + aiConvoy + " ambushed!")
    else
        Debug.MessageBox(DPLC:Plugin.EventMessage(i))
    endif

    FireFlare(ctl, ctl.RedFlareExplosion)
    ctl.PSOSFlareConvoy = 0
    if DPLC:DistantFX.FireDistressFlare(ctl, pos[0], pos[1], z)
        ctl.PSOSFlareConvoy = aiConvoy
    endif
EndFunction

Function RadioCue(DPLC:Controller ctl, bool abUrgent = false) global
    if !ctl.PRadioFreedomOn
        return
    endif
    float now = Utility.GetCurrentRealTime()
    if ctl.PLastRadioCueTime > -50.0 && now >= ctl.PLastRadioCueTime && now - ctl.PLastRadioCueTime < 12.0
        return
    endif
    if DPLC:Plugin.PlayRadioCueChain(abUrgent)
        ctl.PLastRadioCueTime = now
        return
    endif
    Sound cue = Game.GetFormFromFile(0x002408BD, "Fallout4.esm") as Sound  ; UIRadioStatic
    if cue
        cue.Play(DPLC:WorldData.Me(ctl))
        ctl.PLastRadioCueTime = now
    endif
EndFunction

Function TryEventFlare(DPLC:Controller ctl, int i, int aiType) global
    if !ctl.PTickOutdoors
        return
    endif
    float[] fpos = DPLC:Plugin.EventPosition(i)
    if !fpos || fpos.Length < 2
        if aiType == ctl.EVENT_ZONE_ATTACKED
            int fz = DPLC:Plugin.EventZone(i)
            if fz >= 0
                fpos = DPLC:Plugin.ZonePosition(fz)
            endif
        else
            string fnode = DPLC:Plugin.EventNodeId(i)
            if fnode != ""
                fpos = DPLC:Plugin.NodePosition(fnode)
            endif
        endif
    endif
    if !fpos || fpos.Length < 2
        return
    endif
    float fzPos = ctl.PTickZ
    if fpos.Length >= 3 && fpos[2] != 0.0
        fzPos = fpos[2]
    endif
    float fg = DPLC:Plugin.GroundAt(fpos[0], fpos[1], fzPos + 300.0)
    if fg > -999998.0
        fzPos = fg
    endif
    DPLC:DistantFX.FireDistressFlare(ctl, fpos[0], fpos[1], fzPos)
EndFunction

Function FireFlare(DPLC:Controller ctl, Explosion akFlare) global
    if akFlare && DPLC:WorldData.Me(ctl).GetDistance(ctl.PSOSMarker) < ctl.FlareVisibleDistance
        ctl.PSOSMarker.PlaceAtMe(akFlare)
    endif
EndFunction

Function UpdateActiveSOS(DPLC:Controller ctl) global
    if ctl.PDistressFlareVisual && Utility.GetCurrentRealTime() >= ctl.PDistressFlareUntil
        DPLC:DistantFX.ClearDistressFlare(ctl)
    endif
    if ctl.PActiveSOS == 0 || !ctl.PSOSMarker
        return
    endif
    Actor player = DPLC:WorldData.Me(ctl)
    if ctl.PTickOutdoors && ctl.PSOSFlareConvoy != ctl.PActiveSOS
        ObjectReference markerForFlare = ctl.PSOSMarker
        if player.GetWorldSpace() == markerForFlare.GetWorldSpace() && DPLC:DistantFX.FireDistressFlare(ctl, markerForFlare.GetPositionX(), markerForFlare.GetPositionY(), markerForFlare.GetPositionZ())
            ctl.PSOSFlareConvoy = ctl.PActiveSOS
        endif
    endif

    if !ctl.PActiveSOSEngaged
        ; Flat distance: the spot's height comes from the road node and may be off
        ; until the player is there (SpawnFight puts it on the ground).
        float dx = ctl.PTickX - ctl.PSOSMarker.GetPositionX()
        float dy = ctl.PTickY - ctl.PSOSMarker.GetPositionY()
        ; set up before the player can see it (seen 2026-11-21: the convoy and its attackers
        ; appeared when he was right there)
        ; the cheap distance first: the world space and engagement checks only when close
        if Math.Sqrt(dx * dx + dy * dy) <= ctl.SOS_SPAWN_DIST && player.GetWorldSpace() == ctl.PSOSMarker.GetWorldSpace() && DPLC:Plugin.PlayerEngaged(ctl.PActiveSOS)
            ctl.PActiveSOSEngaged = true
            SpawnFight(ctl)
        endif
        return
    endif

    ; Engaged: decide the outcome from the living actors.
    ; An army is lost when none of its men is left. A convoy whose Brahmin fell is not lost
    ; while the fight goes on (seen 2026-11-21: the player killed every Gunner and the
    ; convoy still counted as raided): beaten off, its cargo stays on the road; lost only
    ; if the player leaves the attackers standing there.
    ; read once: each ctl.P... is a call into the Controller (seen 2026-11-20: ~300 ms a tick)
    ; Each side read once a tick, in one DLL call each (seen 2026-11-21: 0.25-0.9 s a tick
    ; asking every one in turn). The convoy was spawned Brahmin first, then its guards.
    Actor[] convoy = ctl.PSpawnedConvoy
    Actor[] attackers = ctl.PSpawnedAttackers
    ObjectReference marker = ctl.PSOSMarker
    bool march = ctl.PActiveSOSMarch
    float[] cf = DPLC:Plugin.GroupFlags(convoy, marker)  ; [flags, distance] a man
    float[] af = DPLC:Plugin.GroupStatus(attackers, marker, ctl.FLED_DISTANCE)  ; [dead, alive, near, leader dead]
    bool brahminAlive = false
    int k = 0
    while k < convoy.Length && k * 2 < cf.Length
        if Math.LogicalAnd(cf[k * 2] as int, 3) == 0 && (march || k == 0)
            brahminAlive = true
        endif
        k += 1
    endwhile
    if !brahminAlive && march
        DPLC:Plugin.ResolveByPlayer(ctl.PActiveSOS, false, 0.0)
        return  ; the Raided event clears the SOS
    endif

    UpdateSOSMorale(ctl, convoy, cf, af)
    int alive = 0
    if ctl.PSOSBroken
        alive = DPLC:MoraleAndCrowd.StillFighting(ctl, ctl.PSpawnedAttackers, marker, true, ctl.FLEE_SOS)
    elseif af.Length >= 2
        alive = af[1] as int
    endif
    if alive > 0 && !brahminAlive
        float lx = ctl.PTickX - ctl.PSOSMarker.GetPositionX()
        float ly = ctl.PTickY - ctl.PSOSMarker.GetPositionY()
        if player.IsDead() || player.GetWorldSpace() != ctl.PSOSMarker.GetWorldSpace() || Math.Sqrt(lx * lx + ly * ly) > ctl.EngageDistance * 1.5
            DPLC:Plugin.NoteDiagnostic("SOS #" + ctl.PActiveSOS + ": the Brahmin fell and the player left " + alive + " attackers there")
            DPLC:Plugin.ResolveByPlayer(ctl.PActiveSOS, false, 0.0)
        endif
        return
    endif
    if alive == 0
        if ctl.PSOSBroken
            DPLC:MoraleAndCrowd.CountEscapees(ctl, ctl.PSpawnedAttackers, ctl.PSOSMarker, ctl.PActiveSOSFaction)
        endif
        ; Survival scales with how many guards made it.
        int guardsAlive = 0
        int guards = 0
        k = 0
        while k < convoy.Length && k * 2 < cf.Length
            if convoy[k] && (march || k > 0)  ; the guards (k 0 is the Brahmin)
                guards += 1
                if Math.LogicalAnd(cf[k * 2] as int, 3) == 0
                    guardsAlive += 1
                endif
            endif
            k += 1
        endwhile
        float survival = 1.0
        if guards > 0
            survival = 0.7 + 0.3 * (guardsAlive as float / guards as float)
        endif
        DPLC:Plugin.NoteDiagnostic("SOS #" + ctl.PActiveSOS + ": attackers beaten, guards " + guardsAlive + " of " + guards + ", Brahmin alive " + brahminAlive)
        DPLC:Plugin.ResolveByPlayer(ctl.PActiveSOS, true, survival, !brahminAlive)
    endif
EndFunction

Function SpawnFight(DPLC:Controller ctl) global
    ctl.PSpawnedAttackers = new Actor[0]
    ctl.PSpawnedConvoy = new Actor[0]
    ; Verified road coordinates keep their deck height when the fight spawns.
    float[] road = DPLC:Plugin.ConvoyPosition(ctl.PActiveSOS)
    if road.Length < 6 || road[5] == 0.0
        DPLC:Ground.Settle(ctl.PSOSMarker)
    endif

    if ctl.PActiveSOSMarch
        ; An army on the march: its Minutemen (up to six of them in 3D), no Brahmin.
        ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
        int men = Math.Ceiling(DPLC:Plugin.ConvoyTroops(ctl.PActiveSOS))
        if men > 6
            men = 6
        elseif men < 2
            men = 2
        endif
        int m = 0
        while soldier && m < men
            ctl.PSpawnedConvoy.Add(ctl.PSOSMarker.PlaceActorAtMe(soldier))
            m += 1
        endwhile
    else
        ctl.PSpawnedConvoy.Add(ctl.PSOSMarker.PlaceActorAtMe(ctl.LvlBrahmin))
        ctl.PSpawnedConvoy.Add(ctl.PSOSMarker.PlaceActorAtMe(ctl.LvlConvoyGuard))
        ctl.PSpawnedConvoy.Add(ctl.PSOSMarker.PlaceActorAtMe(ctl.LvlConvoyGuard))
    endif

    int n = Utility.RandomInt(ctl.AttackersMin, ctl.AttackersMax)
    if ctl.PActiveSOSFaction == "deathclaws"
        n = 1  ; one is plenty
    elseif ctl.PActiveSOSFaction == "ghouls"
        n += 3  ; a swarm
    endif
    ctl.PSOSBroken = false
    ctl.PSOSEscortBroken = false
    ctl.PSOSWaveCalled = false
    ctl.PSOSWave2 = 0
    Actor guard = ctl.PSpawnedConvoy[1]
    if ctl.PActiveSOSFaction == "gunners" && n >= 4
        ctl.PSOSWave2 = n / 3  ; held back: the leader radios for them
        n -= ctl.PSOSWave2
    endif
    ; Armies come from their sector's side, out of sight; creatures from all round.
    float side = 360.0
    if DPLC:MoraleAndCrowd.FactionBreaks(ctl, ctl.PActiveSOSFaction) || ctl.PActiveSOSFaction == "supermutants"
        side = DPLC:MoraleAndCrowd.SideOfHome(ctl, ctl.PSOSMarker, ctl.PActiveSOSFaction)
    endif
    ctl.PSpawnedAttackers = DPLC:MoraleAndCrowd.SpawnGroup(ctl, ctl.PSOSMarker, ctl.PActiveSOSFaction, n, side, 1800.0, 2800.0, guard)
    if (ctl.PActiveSOSFaction == "institute" || ctl.PActiveSOSFaction == "synths") && !DPLC:Plugin.FactionDestroyed(ctl.PActiveSOSFaction)
        DPLC:SettlementWar.TriggerRelayFX(ctl.PSpawnedAttackers)
    endif
    if ctl.PActiveSOSGlowing && ctl.PSpawnedAttackers.Length > 0
        ; One of them is a Glowing One: it takes the first one's place.
        ActorBase glow = Game.GetFormFromFile(0x000B7ED3, "Fallout4.esm") as ActorBase  ; LvlFeralGhoulGlowingOneAggro1024
        Actor first = ctl.PSpawnedAttackers[0]
        if glow && first
            Actor one = first.PlaceActorAtMe(glow)
            if one
                one.StartCombat(guard)
                first.Delete()
                ctl.PSpawnedAttackers[0] = one
            endif
        endif
    endif
EndFunction

; afCf: the convoy's flags this tick (GroupFlags), afAf: the attackers' status (GroupStatus).
Function UpdateSOSMorale(DPLC:Controller ctl, Actor[] akConvoy, float[] afCf, float[] afAf) global
    Actor[] attackers = ctl.PSpawnedAttackers
    string side = ctl.PActiveSOSFaction
    int dead = 0
    bool leaderDown = false
    if afAf.Length >= 4
        dead = afAf[0] as int
        leaderDown = afAf[3] > 0.5
    endif
    bool broken = ctl.PSOSBroken
    if !broken && !ctl.PSOSWaveCalled && ctl.PSOSWave2 > 0 && attackers.Length > 0 && !leaderDown && dead * 2 >= attackers.Length
        ctl.PSOSWaveCalled = true
        Actor[] more = DPLC:MoraleAndCrowd.SpawnGroup(ctl, ctl.PSOSMarker, side, ctl.PSOSWave2, DPLC:MoraleAndCrowd.SideOfHome(ctl, ctl.PSOSMarker, side), 2500.0, 3200.0, DPLC:WorldData.Me(ctl), attackers.Length)
        int k = 0
        while k < more.Length
            attackers.Add(more[k])
            k += 1
        endwhile
        Note("The Gunner leader radios for help. More are coming!")
        return  ; counted afresh next tick, with the new ones
    endif
    bool breaks = DPLC:MoraleAndCrowd.FactionBreaks(ctl, side) && attackers.Length > 0 && ((side == "gunners" && leaderDown) || dead * 2 >= attackers.Length)
    if !broken && (ctl.PSOSWaveCalled || ctl.PSOSWave2 == 0) && breaks
        ctl.PSOSBroken = true
        DPLC:MoraleAndCrowd.BreakGroup(ctl, attackers, ctl.FLEE_SOS, ctl.PSOSMarker, DPLC:MoraleAndCrowd.SideOfHome(ctl, ctl.PSOSMarker, side), side == "gunners")
        DPLC:MoraleAndCrowd.AnnounceBreak(ctl, side, leaderDown)
    elseif !broken && side == "gunners" && attackers.Length > 0 && leaderDown
        ctl.PSOSBroken = true  ; the leader fell before calling the second wave
        ctl.PSOSWave2 = 0
        DPLC:MoraleAndCrowd.BreakGroup(ctl, attackers, ctl.FLEE_SOS, ctl.PSOSMarker, DPLC:MoraleAndCrowd.SideOfHome(ctl, ctl.PSOSMarker, side), true)
        DPLC:MoraleAndCrowd.AnnounceBreak(ctl, side, true)
    endif
    ; Our escort: half the guards down and their morale low, the rest run.
    if !ctl.PSOSEscortBroken
        bool march = ctl.PActiveSOSMarch
        Actor[] guards = new Actor[0]
        int guardsDead = 0
        int g = 0
        while g < akConvoy.Length && g * 2 < afCf.Length
            if akConvoy[g] && (march || g > 0)  ; spawned Brahmin first
                guards.Add(akConvoy[g])
                if Math.LogicalAnd(afCf[g * 2] as int, 1) != 0
                    guardsDead += 1
                endif
            endif
            g += 1
        endwhile
        if guards.Length > 0 && guardsDead * 2 >= guards.Length
            float morale = DPLC:Plugin.ConvoyMorale(ctl.PActiveSOS)
            if morale >= 0.0 && morale < ctl.ESCORT_BREAK_MORALE
                ctl.PSOSEscortBroken = true
                DPLC:MoraleAndCrowd.BreakGroup(ctl, guards, ctl.FLEE_ESCORT, ctl.PSOSMarker, DPLC:MoraleAndCrowd.SideOfHome(ctl, ctl.PSOSMarker, side) + 180.0)
                Note("Our escort breaks and runs!")
            endif
        endif
    endif
EndFunction

Function ClearSOS(DPLC:Controller ctl, bool abWon) global
    ctl.SetObjectiveDisplayed(ctl.SOS_OBJECTIVE, false)
    ctl.SOSAlias.Clear()
    ctl.PActiveSOS = 0
    ctl.PActiveSOSFaction = ""
    ctl.PActiveSOSEngaged = false
    ; Seen 2026-11-21: once saved, the convoy vanished in front of the player. It goes on
    ; its way and is taken off unseen; the dead lie there until he has left.
    LetSpawnsGo(ctl, abWon)
EndFunction

Function LetSpawnsGo(DPLC:Controller ctl, bool abWon) global
    Actor[] convoy = ctl.PSpawnedConvoy
    Actor[] attackers = ctl.PSpawnedAttackers
    ObjectReference goal = ctl.PSOSMarker
    if abWon && goal && convoy.Length > 0
        ; a little way on, away from where the attackers came from
        float away = DPLC:MoraleAndCrowd.SideOfHome(ctl, goal, ctl.PActiveSOSFaction) + 180.0
        goal.SetPosition(goal.GetPositionX() + ctl.SOS_WALK_ON * Math.Sin(away), goal.GetPositionY() + ctl.SOS_WALK_ON * Math.Cos(away), goal.GetPositionZ())
        DPLC:Ground.Settle(goal)
    endif
    Var[] args = new Var[2]
    args[0] = goal
    args[1] = 0.0  ; walk
    int k = 0
    while k < convoy.Length
        Actor a = convoy[k]
        if a
            DPLC:Battle3D.Linger(ctl, a)  ; the dead go to the bodies kept for now
            if abWon && goal && !a.IsDead()
                a.CallFunctionNoWait("PathToReference", args)
            endif
        endif
        k += 1
    endwhile
    k = 0
    while k < attackers.Length
        if attackers[k]
            DPLC:Battle3D.Linger(ctl, attackers[k])
        endif
        k += 1
    endwhile
    ctl.PSpawnedAttackers = new Actor[0]
    ctl.PSpawnedConvoy = new Actor[0]
EndFunction

Function CleanupSpawns(DPLC:Controller ctl) global
    ; Dead or alive, spawned actors are released so they never bloat the save.
    int k = 0
    while k < ctl.PSpawnedAttackers.Length
        if ctl.PSpawnedAttackers[k]
            ctl.PSpawnedAttackers[k].Delete()
        endif
        k += 1
    endwhile
    k = 0
    while k < ctl.PSpawnedConvoy.Length
        if ctl.PSpawnedConvoy[k]
            ctl.PSpawnedConvoy[k].Delete()
        endif
        k += 1
    endwhile
    ctl.PSpawnedAttackers = new Actor[0]
    ctl.PSpawnedConvoy = new Actor[0]
EndFunction

Function SendSettlers(DPLC:Controller ctl, int aiConvoy, string asHome, Actor[] akSettlers) global
    if !ctl.PEscortActors
        ctl.PEscortActors = new Actor[0]
        ctl.PEscortConvoys = new int[0]
        ctl.PEscortHomes = new string[0]
    endif
    int i = 0
    while i < akSettlers.Length && ctl.PEscortActors.Length < 120
        Actor a = akSettlers[i]
        if a && !a.IsDead()
            a.Disable()
            ctl.PEscortActors.Add(a)
            ctl.PEscortConvoys.Add(aiConvoy)
            ctl.PEscortHomes.Add(asHome)
        endif
        i += 1
    endwhile
EndFunction

Function ReturnSettlers(DPLC:Controller ctl, int aiConvoy, bool abRaided) global
    if !ctl.PEscortActors
        return
    endif
    int i = ctl.PEscortConvoys.Length - 1
    while i >= 0
        if ctl.PEscortConvoys[i] == aiConvoy
            Actor a = ctl.PEscortActors[i]
            ObjectReference home = DPLC:WorldData.NodeRef(ctl, ctl.PEscortHomes[i])
            if a
                a.Enable()
                if home
                    a.MoveTo(home)
                endif
                if abRaided && Utility.RandomFloat() >= ctl.SETTLER_ESCAPE_CHANCE
                    a.Kill()
                endif
            endif
            ctl.PEscortActors.Remove(i)
            ctl.PEscortConvoys.Remove(i)
            ctl.PEscortHomes.Remove(i)
        endif
        i -= 1
    endwhile
EndFunction

Function CheckRoadLoot(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    if !ctl.PTickOutdoors
        return
    endif
    float[] at = DPLC:Plugin.RoadLootNear(ctl.PTickX, ctl.PTickY, ctl.RoadLootRadius)
    if at.Length < 2
        return
    endif
    Form bagForm = Game.GetFormFromFile(0x0000000E, "Fallout4.esm")  ; LootBag
    ctl.PRoadLootCursor = DPLC:WorldData.SetMarker(ctl, ctl.PRoadLootCursor)
    if !bagForm || !ctl.PRoadLootCursor
        return
    endif
    ctl.PRoadLootCursor.SetPosition(at[0], at[1], ctl.PTickZ)
    DPLC:Ground.Settle(ctl.PRoadLootCursor)
    Form[] items = DPLC:WorldData.FormsOf(ctl, DPLC:Plugin.TakeRoadLootIDs(at[0], at[1], 50.0))
    int[] counts = DPLC:Plugin.LastLootCounts()
    ObjectReference bag = ctl.PRoadLootCursor.PlaceAtMe(bagForm, 1, false, false, true)
    int i = 0
    while bag && i < items.Length && i < counts.Length
        if items[i] && counts[i] > 0
            bag.AddItem(items[i], counts[i], true)
        endif
        i += 1
    endwhile
    Note("C.H.A.S.E.: the lost convoy's cargo is near.")
EndFunction

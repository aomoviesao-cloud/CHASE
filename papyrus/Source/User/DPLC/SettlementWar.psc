Scriptname DPLC:SettlementWar Hidden
{Modular helper extracted from DPLC:Controller.}

Function OnPlayerLocationChange(DPLC:Controller ctl, Location akOldLoc, Location akNewLoc) global
    if akOldLoc && akOldLoc.IsCleared()
        string lair = DPLC:WorldData.LairAtLocation(ctl, akOldLoc)
        if lair != "" && DPLC:Plugin.LairEmptied(lair)
            DPLC:Events.Note(DPLC:Plugin.NodeName(lair) + " is cleared: no man's land. Send men to hold it.")
        elseif lair == ""
            int zone = ZoneAtLocation(ctl, akOldLoc)
            if zone >= 0 && DPLC:Plugin.ZoneEmptied(zone)
                DPLC:Events.Note(DPLC:Plugin.ZoneName(zone) + " is cleared: no man's land. Send men to hold it.")
            endif
        endif
    endif
    if akNewLoc && !akNewLoc.IsCleared()
        string lair = DPLC:WorldData.LairAtLocation(ctl, akNewLoc)
        if lair != "" && DPLC:Plugin.LairHeld(lair)
            ; Our garrison keeps it clear (the respawned
            ; generic enemies are swept); an empty lair is retaken (ZoneAttacked event).
            if DPLC:Plugin.LairFoundRespawned(lair) == 1
                DPLC:Events.Note("Our garrison at " + DPLC:Plugin.NodeName(lair) + " cleared out stragglers.")
            endif
        endif
    endif
EndFunction

Function CatchUpCleared(DPLC:Controller ctl) global
    int count = DPLC:Plugin.LairCount()
    int i = 0
    while i < count
        string lair = DPLC:Plugin.LairAt(i)
        if !DPLC:Plugin.LairHeld(lair)
            Location loc = DPLC:WorldData.NodeLocation(ctl, lair)
            if loc && loc.IsCleared() && DPLC:Plugin.LairEmptied(lair)
                DPLC:Events.Note(DPLC:Plugin.NodeName(lair) + " was cleared: no man's land. Send men to hold it.")
            endif
        endif
        i += 1
    endwhile
    int zones = DPLC:Plugin.ZoneCount()
    int done = 0
    int perMinute = ctl.CLEARED_SCAN_PER_MINUTE  ; read once (each ctl.X is a call)
    int at = ctl.PClearedScanAt
    while zones > 0 && done < perMinute
        if at >= zones
            at = 0
        endif
        int z = at
        at += 1
        done += 1
        if DPLC:Plugin.ZoneClearMethod(z) == 1 && !DPLC:Plugin.ZoneVacant(z)
            Location loc = DPLC:HolotapeUI.ZoneLocation(ctl, z)
            if loc && loc.IsCleared() && DPLC:Plugin.ZoneEmptied(z)
                DPLC:Events.Note(DPLC:Plugin.ZoneName(z) + " was cleared: no man's land. Send men to hold it.")
            endif
        endif
    endwhile
    ctl.PClearedScanAt = at
EndFunction

Function CheckVacantLairs(DPLC:Controller ctl) global
    ; The game's cleared flags of every lair and sector, read in one DLL call (seen
    ; 2026-11-21: one Location lookup and IsCleared each in Papyrus took 0.5-0.6 s a minute).
    ; It no longer waits for a frame (bound thread-safe), nor do its notes (2026-11-27: a
    ; burst of them after a load took 1.2-1.9 s, one frame each).
    string[] notes = DPLC:Plugin.ClearedScan()
    int i = 0
    while i < notes.Length
        DPLC:Events.Note(notes[i])
        i += 1
    endwhile
    ; The game keeps a place's Location cleared while its outdoor cells respawn (seen
    ; 2026-11-21 at the Gwinnett Restaurant): look whether its people stand there again
    ; (the DLL looks only with the player outdoors, and redraws the map if it changed).
    ; The look waits for a frame: only when a cleared place's people stood near (asked
    ; first without a wait).
    if ctl.PTickOutdoors && DPLC:Plugin.AnyClearedSiteNear(ctl.PTickX, ctl.PTickY)
        DPLC:Plugin.LookAtClearedSites()
    endif
EndFunction

int Function ZoneAtLocation(DPLC:Controller ctl, Location akLoc) global
    int count = DPLC:Plugin.ZoneCount()
    int i = 0
    while i < count
        if DPLC:Plugin.ZoneClearMethod(i) == 1 && DPLC:HolotapeUI.ZoneLocation(ctl, i) == akLoc
            return i
        endif
        i += 1
    endwhile
    return -1
EndFunction

Function CheckAreaClear(DPLC:Controller ctl, Actor akPlayer) global
    if !ctl.PVacantAway || ctl.PVacantAway.Length < 128
        ctl.PVacantAway = new bool[128]
    endif
    float px = ctl.PTickX
    float py = ctl.PTickY
    ; Retaken: vacant area sectors.
    int[] zones = DPLC:Plugin.VacantZones()
    int i = 0
    while i < zones.Length
        int z = zones[i]
        if z < 128 && DPLC:Plugin.ZoneClearMethod(z) == 2
            float[] area = DPLC:Plugin.ZoneArea(z)
            if area.Length >= 3
                float d = Math.Sqrt((px - area[0]) * (px - area[0]) + (py - area[1]) * (py - area[1]))
                if d > area[2] + 1500.0
                    ctl.PVacantAway[z] = true
                elseif ctl.PVacantAway[z] && d <= AreaReach(ctl, area[2]) && HostilesAround(ctl, z, area) >= 2 && DPLC:Plugin.ZoneRetaken(z)
                    ctl.PVacantAway[z] = false
                    DPLC:Events.Note("The enemy is back at " + DPLC:Plugin.ZoneName(z) + ".")
                endif
            endif
        endif
        i += 1
    endwhile
    ; Cleared: the sector the player stands in.
    if ctl.PAreaZone < 0
        ctl.PAreaZone = DPLC:Plugin.AreaZoneNear(px, py)
        ctl.PAreaSeen = false
        if ctl.PAreaZone < 0
            return
        endif
    endif
    float[] here = DPLC:Plugin.ZoneArea(ctl.PAreaZone)
    if here.Length < 3 || DPLC:Plugin.ZoneVacant(ctl.PAreaZone) || DPLC:Plugin.ZoneClearMethod(ctl.PAreaZone) != 2
        ctl.PAreaZone = -1
        return
    endif
    float dist = Math.Sqrt((px - here[0]) * (px - here[0]) + (py - here[1]) * (py - here[1]))
    if dist > AreaReach(ctl, here[2]) + 500.0
        ctl.PAreaZone = -1  ; he left before it was cleared
        return
    endif
    int left = HostilesAround(ctl, ctl.PAreaZone, here)
    if left > 0
        ctl.PAreaSeen = true
    elseif ctl.PAreaSeen && DPLC:Plugin.ZoneEmptied(ctl.PAreaZone)
        if ctl.PAreaZone < 128
            ctl.PVacantAway[ctl.PAreaZone] = false
        endif
        DPLC:Events.Note(DPLC:Plugin.ZoneName(ctl.PAreaZone) + " is cleared: no man's land. Send men to hold it.")
        ctl.PAreaZone = -1
    endif
EndFunction

float Function AreaReach(DPLC:Controller ctl, float afRadius) global
    float reach = afRadius * 0.5
    if reach > 3000.0
        reach = 3000.0
    endif
    return reach
EndFunction

int Function HostilesAround(DPLC:Controller ctl, int aiZone, float[] afArea) global
    Faction who = Game.GetFormFromFile(FactionFormOf(ctl, DPLC:Plugin.ZoneFaction(aiZone)), "Fallout4.esm") as Faction
    if !who
        return 0
    endif
    return DPLC:Plugin.SweepTargetsNear(afArea[0], afArea[1], afArea[2], who).Length  ; living, captives left out
EndFunction

Actor[] Function ActorsOf(DPLC:Controller ctl, int[] aiIds) global
    Actor[] out = new Actor[0]
    int k = 0
    while k < aiIds.Length
        Actor a = Game.GetForm(aiIds[k]) as Actor
        if a
            out.Add(a)
        endif
        k += 1
    endwhile
    return out
EndFunction

Function OnWar2Event(DPLC:Controller ctl, int i, int aiType) global
    string note = DPLC:Plugin.EventNote(i)
    if aiType == ctl.EVENT_SOLDIER_PROMOTED
        DPLC:Events.Note("Promoted: " + note + ".")
    elseif aiType == ctl.EVENT_SOLDIER_FELL
        if DPLC:Plugin.EventFlag(i)
            DPLC:Events.Note("Agent " + note + " was killed by our own fire.")
        else
            DPLC:Events.Note(note + " has fallen.")
        endif
    elseif aiType == ctl.EVENT_SPY_REPORT
        DPLC:Events.Note(note)
    elseif aiType == ctl.EVENT_SPY_CAUGHT
        DPLC:Events.Note("Our agent " + note + " was caught.")
    elseif aiType == ctl.EVENT_ENEMY_SPY_CAUGHT
        DPLC:Events.Note(note)
    elseif aiType == ctl.EVENT_DAILY_REPORT
        if UI.IsMenuOpen(ctl.WINDOW_MENU)
            ctl.PPendingDailyReport = true
            DPLC:CommandWindow.WindowToast(ctl, "Morning report ready.")
        elseif !DPLC:WorldData.Me(ctl).IsInCombat()
            Debug.MessageBox(DPLC:Plugin.DailyReportText())
        endif
    elseif aiType == ctl.EVENT_FRONT_ORDER
        DPLC:Events.Note(note)
    elseif aiType == ctl.EVENT_ENEMY_RELIEF
        if note != ""
            DPLC:Events.Note(note)
        endif
        int battle = DPLC:Plugin.EventBattle(i)
        if !DPLC:Plugin.EventFlag(i)
            if battle == ctl.PBattle3DId && ctl.PBattle3DId > 0
                string fac = ctl.PBattle3DFaction
                if fac == ""
                    fac = DPLC:Plugin.EventFaction(i)
                endif
                if fac != "institute" && fac != "synths"
                    ObjectReference shooter = None
                    int k = 0
                    while !shooter && ctl.PEnemy3D && k < ctl.PEnemy3D.Length
                        if ctl.PEnemy3D[k] && !ctl.PEnemy3D[k].IsDead() && !ctl.PEnemy3D[k].IsDisabled()
                            shooter = ctl.PEnemy3D[k]
                        endif
                        k += 1
                    endwhile
                    if !shooter
                        shooter = ctl.PBattle3DMarker
                    endif
                    Form flare = Game.GetFormFromFile(0x00157CB6, "Fallout4.esm")  ; FlareGunExplosionNEW
                    if !flare
                        flare = ctl.RedFlareExplosion
                    endif
                    if shooter && flare
                        shooter.PlaceAtMe(flare)
                    endif
                endif
            endif
        elseif battle == ctl.PBattle3DId && ctl.PBattle3DId > 0
            SpawnRelief3D(ctl, DPLC:Plugin.EventZone(i), DPLC:Plugin.EventOurs(i))
        elseif battle == ctl.PInsideBattle && ctl.PInsideBattle > 0
            DPLC:Events.Note("Enemy reinforcements reached the yard outside!")
        endif
    elseif aiType == ctl.EVENT_FEINT_REVEALED
        DPLC:Events.Note(note)
    elseif aiType == ctl.EVENT_SITE_GREW || aiType == ctl.EVENT_SITE_LOST
        if DPLC:Plugin.EventFlag(i) || aiType == ctl.EVENT_SITE_LOST  ; ours, or a place changing hands
            ctl.PSiteNotes += 1
            if ctl.PSiteNotes <= 2  ; many places can grow in one tick: two notices, then a count
                DPLC:Events.Note(note)
            elseif ctl.PSiteNotes == 3
                DPLC:Events.Note("Other places change too. See the morning report.")
            endif
        endif
    endif
EndFunction

Function SpawnRelief3D(DPLC:Controller ctl, int aiFromZone, float afMen) global
    if !ctl.PBattle3DMarker || ctl.PEnemy3DBroken
        return
    endif
    int count = Math.Ceiling(afMen)
    int cap = DPLC:Plugin.Battle3DMax() / 2
    if cap < 2
        cap = 2
    endif
    if count > cap
        count = cap
    endif
    if count < 1
        count = 1
    endif
    string side3D = ctl.PBattle3DFaction
    float side = Utility.RandomFloat(0.0, 360.0)
    float[] from = DPLC:Plugin.ReliefOriginPos(aiFromZone, side3D)
    if from.Length >= 2
        side = DPLC:DistantFX.HeadingOf(ctl, from[0] - ctl.PBattle3DMarker.GetPositionX(), from[1] - ctl.PBattle3DMarker.GetPositionY())
    endif
    ; How they come (lore): intact Institute synths teleport in by relay; intact
    ; Brotherhood drops from vertibirds with smoke and a Knight; the rest march in on foot.
    bool destroyed = DPLC:Plugin.FactionDestroyed(side3D)
    bool synthRelay = (side3D == "synths" || side3D == "institute") && !destroyed
    bool bosDrop = side3D == "brotherhood" && !destroyed
    float near = 2200.0
    float far = 3000.0
    string say = "Enemy reinforcements coming in!"
    if synthRelay
        near = 450.0
        far = 950.0
        say = "Synths teleport in!"
    elseif bosDrop
        near = 1200.0
        far = 1800.0
        say = "A vertibird drops Brotherhood soldiers!"
    endif
    if bosDrop
        float dropDist = (near + far) * 0.5
        float dropX = ctl.PBattle3DMarker.GetPositionX() + dropDist * Math.Sin(side)
        float dropY = ctl.PBattle3DMarker.GetPositionY() + dropDist * Math.Cos(side)
        float dropZ = ctl.PBattle3DMarker.GetPositionZ()
        ctl.PDistantCursor = DPLC:WorldData.SetMarker(ctl, ctl.PDistantCursor)
        if ctl.PDistantCursor
            ctl.PDistantCursor.SetPosition(dropX, dropY, dropZ)
            DPLC:Ground.Settle(ctl.PDistantCursor)
            Form smoke = Game.GetFormFromFile(0x000A133A, "Fallout4.esm")  ; ArtillerySmokeFlareExplosion
            if smoke
                ctl.PDistantCursor.PlaceAtMe(smoke)
            endif
        endif
    endif
    int spawnCount = count
    bool addKnight = bosDrop && count >= 3
    if addKnight
        spawnCount = count - 1
    endif
    Actor[] relief = DPLC:MoraleAndCrowd.SpawnGroup(ctl, ctl.PBattle3DMarker, side3D, spawnCount, side, near, far, DPLC:WorldData.Me(ctl), ctl.PEnemy3D.Length)
    if addKnight
        int knightId = 0x00077D21  ; LvlBoSSoldier_PowerArmor_Semi
        if Utility.RandomInt(0, 1) == 1
            knightId = 0x0016015F  ; LvlBoSSoldier_PowerArmor_Auto
        endif
        ActorBase knightBase = Game.GetFormFromFile(knightId, "Fallout4.esm") as ActorBase
        ObjectReference dropAt = ctl.PDistantCursor
        if !dropAt
            dropAt = ctl.PBattle3DMarker
        endif
        if knightBase && dropAt
            Actor knight = dropAt.PlaceActorAtMe(knightBase)
            if knight
                DPLC:Ground.Settle(knight)
                knight.StartCombat(DPLC:WorldData.Me(ctl))
                relief.Add(knight)
            endif
        endif
    endif
    if synthRelay
        TriggerRelayFX(relief)
    endif
    DPLC:Battle3D.AddAll(ctl, ctl.PEnemy3D, relief)
    if ctl.POur3D && ctl.POur3D.Length > 0
        DPLC:Battle3D.StartFighting(ctl, relief, ctl.POur3D)
    endif
    ctl.PBattle3DEnemy += afMen
    DPLC:Events.Note(say)
EndFunction

Function TriggerRelayFX(Actor[] akActors) global
    if !akActors || akActors.Length == 0
        return
    endif
    Form teleBoom = Game.GetFormFromFile(0x0015FF5E, "Fallout4.esm")  ; TeleportFXExplosion
    EffectShader teleFx = Game.GetFormFromFile(0x000F62AE, "Fallout4.esm") as EffectShader  ; TeleportInFXS fallback
    int k = 0
    while k < akActors.Length
        Actor a = akActors[k]
        if a && !a.IsDead()
            if teleBoom
                a.PlaceAtMe(teleBoom)
            endif
            if !DPLC:Plugin.PlayRelayTeleportFX(a, 2.0) && teleFx
                teleFx.Play(a, 2.0)
            endif
        endif
        k += 1
    endwhile
EndFunction

Function OnWarEvent(DPLC:Controller ctl, int i, int aiType) global
    int zone = DPLC:Plugin.EventZone(i)
    string name = DPLC:Plugin.ZoneName(zone)
    string scouts = DPLC:Plugin.EventNote(i)
    if scouts != "" && aiType == ctl.EVENT_ZONE_ATTACKED
        DPLC:Events.Note(scouts)  ; the enemy's plan, seen coming
    endif
    if aiType == ctl.EVENT_ZONE_TAKEN
        float[] salvage = DPLC:Plugin.LastSalvage()
        if salvage.Length >= 4 && (salvage[3] as int) == zone && (salvage[0] >= 1.0 || salvage[2] >= 1.0)
            DPLC:Events.Note("Salvage: " + (salvage[0] as int) + " weapons, " + (salvage[1] as int) + " supplies, " + (salvage[2] as int) + " freed captives join.")
        endif
    endif
    if aiType == ctl.EVENT_ZONE_TAKEN
        string enemy = DPLC:Plugin.EventFaction(i)
        if scouts == "occupied"
            ; no man's land walked into: the march notice says so
        elseif DPLC:Plugin.EventFlag(i)
            DPLC:Events.Note("Minutemen have secured " + name + ". The " + enemy + " are broken!")
        elseif enemy == "gunners"
            DPLC:Events.Note("Minutemen have secured " + name + ". The Gunners fall back in order.")
        else
            DPLC:Events.Note("Minutemen have secured " + name + ". The " + enemy + " scatter.")
        endif
    elseif aiType == ctl.EVENT_ZONE_ATTACKED
        OnZoneAttacked(ctl, i, zone, name)
    elseif aiType == ctl.EVENT_ZONE_HELD
        DPLC:Events.Note(name + " defended. The enemy assault has been repelled.")
    elseif aiType == ctl.EVENT_ZONE_LOST
        if DPLC:Plugin.EventFlag(i)
            DPLC:Events.Note("Minutemen have withdrawn from " + name + ". The garrison is safe.")
        else
            DPLC:Events.Note(name + " has fallen.")
        endif
    elseif aiType == ctl.EVENT_CHECKPOINT_LOST
        if DPLC:Plugin.EventFlag(i)
            DPLC:Events.Note("Checkpoint at " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " taken by the " + DPLC:Plugin.EventFaction(i) + ".")
        else
            DPLC:Events.Note("Checkpoint at " + DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i)) + " overrun.")
        endif
    else
        OnBattleEvent(ctl, i, aiType, name)
    endif
EndFunction

Function OnPostEvent(DPLC:Controller ctl, int i, int aiType) global
    string place = DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i))
    string enemy = DPLC:Plugin.EventFaction(i)
    if aiType == ctl.EVENT_ENEMY_POST_BUILT
        if DPLC:Plugin.EventFlag(i)
            DPLC:Events.Note("The " + enemy + " have advanced their post to " + place + ".")
        else
            DPLC:Events.Note("Scouts report a new " + enemy + " position at " + place + ".")
        endif
    elseif aiType == ctl.EVENT_ENEMY_POST_GONE
        if DPLC:Plugin.EventFlag(i)
            DPLC:Events.Note("Minutemen have destroyed the " + enemy + " post at " + place + ".")
        else
            DPLC:Events.Note("The " + enemy + " have abandoned their position at " + place + ".")
        endif
    elseif aiType == ctl.EVENT_CHECKPOINT_CAPTURED
        int holding = DPLC:Plugin.EventBattleNumbers(i)[0] as int
        if holding > 0
            string holders = " Minutemen hold the post."
            if holding == 1
                holders = " Minuteman holds the post."
            endif
            DPLC:Events.Note("Our forces have secured " + place + ". " + holding + holders)
        else
            ; taken by the player alone (2026-11-24): empty until our men come
            float[] claim = DPLC:Plugin.PostClaim(DPLC:Plugin.EventNodeId(i))
            int back = 12
            if claim.Length >= 2
                back = claim[1] as int
            endif
            DPLC:Events.Note("The post at " + place + " is ours but empty. Send men from the Posts tab before they come back (about " + back + " h).")
        endif
    elseif aiType == ctl.EVENT_CHECKPOINT_SCUTTLED
        DPLC:Events.Note("Our post at " + place + " is blown up. The men fall back.")
    elseif aiType == ctl.EVENT_DIVERSION_DRAWN
        string sector = DPLC:Plugin.ZoneName(DPLC:Plugin.EventZone(i))
        DPLC:Events.Note("Feint at " + sector + " successful. Enemy units diverted for " + (DPLC:Plugin.EventHoldHours(i) as int) + " h.")
    endif
EndFunction

Function RaidEnded(DPLC:Controller ctl, int i, bool abWon) global
    int zone = DPLC:Plugin.EventZone(i)
    if abWon
        string note = DPLC:Plugin.EventNote(i)
        if note != ""
            DPLC:Events.Note(note)
        endif
        float[] loot = DPLC:Plugin.LastSalvage()
        if loot.Length >= 4 && (loot[3] as int) == zone && (loot[0] >= 1.0 || loot[1] >= 1.0)
            DPLC:Events.Note("Raid loot: " + (loot[0] as int) + " weapons, " + (loot[1] as int) + " supplies.")
        endif
    endif
    float[] n = DPLC:Plugin.EventBattleNumbers(i)
    ctl.PLastRaidZone = zone
    ctl.PLastRaidDay = Utility.GetCurrentGameTime()
    ctl.PLastRaidMen = 0.0
    if n.Length >= 1
        ctl.PLastRaidMen = n[0]
    endif
EndFunction

Function CheckRaidWipeOut(DPLC:Controller ctl) global
    if ctl.PLastRaidZone < 0
        return
    endif
    if Utility.GetCurrentGameTime() - ctl.PLastRaidDay > ctl.RAID_OFFER_DAYS
        ctl.PLastRaidZone = -1
        return
    endif
    if !DPLC:Plugin.ZoneVacant(ctl.PLastRaidZone)
        return
    endif
    int zone = ctl.PLastRaidZone
    ctl.PLastRaidZone = -1  ; asked once
    float men = ctl.PLastRaidMen
    if men > DPLC:Plugin.Manpower()
        men = DPLC:Plugin.Manpower()
    endif
    men = Math.Floor(men)
    if men < 1.0 || !ctl.DPLC_OrderConfirmMenu
        return
    endif
    Location loc = DPLC:HolotapeUI.ZoneLocation(ctl, zone)
    LocationAlias where = ctl.GetAlias(ctl.ORDER_LOCATION_ALIAS) as LocationAlias
    if where && loc
        where.ForceLocationTo(loc)
        DPLC:Plugin.SetAliasText(ctl, ctl.ORDER_LOCATION_ALIAS, loc)
    endif
    DPLC:Events.Note(DPLC:Plugin.ZoneName(zone) + " is empty after the raid. Hold it?")
    if ctl.DPLC_OrderConfirmMenu.Show(men, 100.0) != 0
        return  ; Cancel
    endif
    int id = DPLC:Plugin.StartMarch(ctl.ORDER_ASSAULT, DPLC:Plugin.ZoneId(zone), men, 0.0, ctl.PLAN_FRONTAL)
    if id == -999999
        Debug.MessageBox(DPLC:Plugin.ZoneName(zone) + ": " + (men as int) + " Minutemen take it without a fight.")
    elseif id > 0
        Debug.MessageBox(DPLC:Plugin.ZoneName(zone) + ": army #" + id + " (" + (men as int) + " Minutemen) marches to hold it.\nArrives in about " + (Math.Ceiling(DPLC:Plugin.MarchHoursLeft(id)) as int) + " h.")
    endif
EndFunction

Function OnBattleEvent(DPLC:Controller ctl, int i, int aiType, string asSector) global
    int battle = DPLC:Plugin.EventBattle(i)
    float[] n = DPLC:Plugin.EventBattleNumbers(i)
    int kind = DPLC:Plugin.EventBattleKind(i)
    if kind == ctl.BATTLE_SETTLEMENT_DEFENSE || kind == ctl.BATTLE_LIBERATION || kind == ctl.BATTLE_UPRISING || kind == ctl.BATTLE_POST_ASSAULT
        asSector = DPLC:Plugin.NodeName(DPLC:Plugin.EventNodeId(i))
    endif
    if aiType == ctl.EVENT_BATTLE_STARTED
        DPLC:Events.Note("Battle #" + battle + " has begun at " + asSector + ". Stand your ground!")
    elseif aiType == ctl.EVENT_BATTLE_REPORT && n.Length >= 3
        int r = DPLC:Plugin.EventRound(i)
        string note = DPLC:Plugin.EventNote(i)
        if DPLC:Plugin.EventOutcome(i) == 0 && (r == 1 || r % ctl.PReportEveryRounds == 0 || n[2] < 40.0)
            if note != ""
                DPLC:Events.Note("Battle #" + battle + ", hour " + r + ": " + note)
            endif
            DPLC:Events.Note("Battle #" + battle + ", hour " + r + ": " + (n[0] as int) + " of ours, about " + (n[1] as int) + " of theirs. Morale " + (n[2] as int) + ".")
        endif
    elseif aiType == ctl.EVENT_BATTLE_ENDED
        int outcome = DPLC:Plugin.EventOutcome(i)
        string result = "won"
        if outcome == 2
            result = "lost"
        elseif outcome == 3
            result = "lost: our men broke and ran"
        elseif outcome == 4
            result = "over: we fell back in order"
        endif
        if outcome == 1
            DPLC:Events.Note("Victory! Battle #" + battle + " at " + asSector + " is won. Regroup and treat the wounded.")
        else
            DPLC:Events.Note("Battle #" + battle + " at " + asSector + " " + result + ".")
        endif
        if kind == ctl.BATTLE_RAID
            RaidEnded(ctl, i, outcome == 1)
        endif
    elseif aiType == ctl.EVENT_COMMANDER_WOUNDED
        DPLC:Events.Note("Our field commander has been wounded and will be out for several days.")
    endif
EndFunction

Function OnZoneAttacked(DPLC:Controller ctl, int i, int aiZone, string asName) global
    if !DPLC:Plugin.ZoneUnderAttack(aiZone)
        return  ; already settled while the event waited: its own event reports it
    endif
    float hours = DPLC:Plugin.EventHoldHours(i)
    if !ctl.DPLC_ZoneAttackMenu
        DPLC:Events.Note("Enemy counterattack on " + asName + " in " + (hours as int) + " h. Prepare defensive positions!")
        return
    endif
    float chance = DPLC:Plugin.EventWinChance(i) * 100.0
    if UI.IsMenuOpen(ctl.WINDOW_MENU)
        if !ctl.PPendingZoneAttacks
            ctl.PPendingZoneAttacks = new int[0]
            ctl.PPendingZoneChances = new float[0]
            ctl.PPendingZoneHours = new float[0]
        endif
        if ctl.PPendingZoneAttacks.Find(aiZone) < 0
            ctl.PPendingZoneAttacks.Add(aiZone)
            ctl.PPendingZoneChances.Add(chance)
            ctl.PPendingZoneHours.Add(hours)
        endif
        DPLC:CommandWindow.WindowToast(ctl, "Counterattack on " + asName + "!")
        return
    endif
    ShowZoneAttackPrompt(ctl, aiZone, chance, hours)
EndFunction

Function ShowZoneAttackPrompt(DPLC:Controller ctl, int aiZone, float afChance, float afHours) global
    if !ctl.DPLC_ZoneAttackMenu || !DPLC:Plugin.ZoneUnderAttack(aiZone)
        return
    endif
    LocationAlias sector = ctl.GetAlias(ctl.WAR_SECTOR_ALIAS) as LocationAlias
    Location loc = DPLC:HolotapeUI.ZoneNameLocation(ctl, aiZone)  ; most sectors have no lair node
    if sector && loc
        sector.ForceLocationTo(loc)
    endif
    DPLC:Plugin.SetAliasText(ctl, ctl.WAR_SECTOR_ALIAS, loc)
    if ctl.DPLC_ZoneAttackMenu.Show(afChance, afHours) == 1
        DPLC:Plugin.WithdrawZone(aiZone)  ; ZoneLost (withdrawn) follows
    endif
EndFunction

Function OnSettlementEvent(DPLC:Controller ctl, int i, int aiType) global
    string node = DPLC:Plugin.EventNodeId(i)
    string name = DPLC:Plugin.NodeName(node)
    string enemy = DPLC:Plugin.EventFaction(i)
    if aiType == ctl.EVENT_SETTLEMENT_ATTACKED
        OnSettlementAttacked(ctl, i, node, name)
    elseif aiType == ctl.EVENT_SETTLEMENT_HELD
        DPLC:Events.Note(name + " held. The " + enemy + " were driven off.")
        if node == ctl.PDefendNode
            ctl.SetObjectiveCompleted(ctl.DEFEND_OBJECTIVE)
            EndDefense(ctl)
        endif
    elseif aiType == ctl.EVENT_SETTLEMENT_OCCUPIED
        if DPLC:Plugin.EventFlag(i)
            DPLC:Events.Note("We left " + name + " to the " + enemy + ". The garrison is safe.")
        else
            DPLC:Events.Note(name + " has fallen to the " + enemy + ".")
        endif
        if node == ctl.PDefendNode
            ctl.SetObjectiveFailed(ctl.DEFEND_OBJECTIVE)
            EndDefense(ctl)
        endif
        RefreshOccupied(ctl)
    elseif aiType == ctl.EVENT_SETTLEMENT_LIBERATED
        DPLC:Events.Note(name + " is free again.")
        RefreshOccupied(ctl)
    elseif aiType == ctl.EVENT_SETTLEMENT_UPRISING
        ; A battle in rounds. Getting there while it lasts brings the occupiers out and
        ; the settlers fight beside you. Its Liberate marker shows if it is the one picked.
        DPLC:Events.Note("Uprising at " + name + "! The settlers fight the " + enemy + ".")
        if node == ctl.PLiberateNode
            ctl.SetObjectiveDisplayed(ctl.LIBERATE_OBJECTIVE, true, true)
        endif
    elseif aiType == ctl.EVENT_UPRISING_CRUSHED
        DPLC:Events.Note("Uprising at " + name + " crushed by the " + enemy + ".")
        Reprisal(ctl, node, name)
    endif
EndFunction

ObjectReference Function GunsWorkbench(DPLC:Controller ctl) global
    return DPLC:WorldData.NodeRef(ctl, DPLC:Plugin.ArtilleryNodeId())
EndFunction

Function UpdateShells(DPLC:Controller ctl) global
    ; v25 artillery arsenal and per-settlement battery shells self-produce in the simulation.
EndFunction

Function OnArtilleryFired(DPLC:Controller ctl, int i) global
    string node = DPLC:Plugin.EventNodeId(i)
    string place = "the road"
    if node != ""
        place = DPLC:Plugin.NodeName(node)
    elseif DPLC:Plugin.EventZone(i) >= 0
        place = DPLC:Plugin.ZoneName(DPLC:Plugin.EventZone(i))
    endif
    DPLC:Events.Note("Artillery engaged targets near " + place + ". Ammunition remaining: " + DPLC:Plugin.TotalArtilleryShells() + " shells.")
EndFunction

Function Reprisal(DPLC:Controller ctl, string asNode, string asName) global
    ObjectReference workbench = DPLC:WorldData.NodeRef(ctl, asNode)
    WorkshopScript ws = workbench as WorkshopScript
    if !ws || !ws.WorkshopParent
        return
    endif
    ObjectReference[] linked = workbench.GetRefsLinkedToMe(ws.WorkshopParent.WorkshopItemKeyword)
    Actor[] victims = new Actor[0]
    int k = 0
    while k < linked.Length
        Actor a = linked[k] as Actor
        if a && (a as WorkshopNPCScript) && !(a as CompanionActorScript) && !a.IsDead() && !a.IsDisabled() && !a.IsEssential() && !a.IsPlayerTeammate()
            ActorBase base = a.GetLeveledActorBase()
            if base && !base.IsUnique() && victims.Length < 100
                victims.Add(a)
            endif
        endif
        k += 1
    endwhile
    int n = Utility.RandomInt(ctl.REPRISAL_MIN, ctl.REPRISAL_MAX)
    if n > victims.Length
        n = victims.Length
    endif
    int killed = 0
    while killed < n
        int pick = Utility.RandomInt(0, victims.Length - 1)
        victims[pick].Kill()
        victims.Remove(pick)
        killed += 1
    endwhile
    DPLC:Plugin.NoteDiagnostic("Reprisal at " + asNode + ": " + killed + " killed of " + (killed + victims.Length) + " generic settlers")
    if killed > 0
        DPLC:Events.Note("Reprisal at " + asName + ": " + killed + " settlers killed.")
    endif
EndFunction

Function RefreshOccupied(DPLC:Controller ctl) global
    RefreshOccupiedEx(ctl, false)
EndFunction

; abAll: every settlement's names set again (after a load: the game does not save them).
; Else only those whose occupied state changed since they were last set (seen 2026-11-27:
; an occupation took most of a 1 s tick, each settlement costing a few frames: its forms,
; the workshop script's map marker, the rename), the state last set kept in the DLL.
Function RefreshOccupiedEx(DPLC:Controller ctl, bool abAll) global
    RefCollectionAlias occupied = ctl.GetAlias(ctl.OCCUPIED_ALIAS) as RefCollectionAlias
    if occupied
        occupied.RemoveAll()
    endif
    int shown = 0
    string chosen = ctl.PLiberateNode
    int count = DPLC:Plugin.DestinationCount("")
    int i = 0
    while i < count
        string node = DPLC:Plugin.DestinationAt("", i)
        bool isOccupied = DPLC:Plugin.SettlementOccupied(node)
        if abAll || DPLC:Plugin.MemoInt("occupied:" + node, -1) != (isOccupied as int)
            Location loc = DPLC:WorldData.NodeLocation(ctl, node)
            if loc
                ObjectReference marker = None
                WorkshopScript ws = DPLC:WorldData.NodeRef(ctl, node) as WorkshopScript
                if ws
                    marker = ws.myMapMarker
                endif
                DPLC:Plugin.MarkOccupied(loc, marker, isOccupied)
            endif
            DPLC:Plugin.SetMemoInt("occupied:" + node, isOccupied as int)
        endif
        ; Only the one picked in the command window is marked (2026-11-22: with several
        ; settlements taken the map was covered in Liberate markers).
        if isOccupied && occupied && node == chosen
            ObjectReference workshop = DPLC:WorldData.NodeRef(ctl, node)
            if workshop
                occupied.AddRef(workshop)
                shown += 1
            endif
        endif
        i += 1
    endwhile
    if shown == 0 && chosen != ""
        ctl.PLiberateNode = ""  ; freed, or the pick was not occupied any more
    endif
    ; The Pip-Boy copies marker names at load, so a rename shows only after the next
    ; load. Rebuilding its map data (RefreshPipboyMap) froze the Pip-Boy: not used.
    if shown > 0
        ctl.SetObjectiveCompleted(ctl.LIBERATE_OBJECTIVE, false)
        ctl.SetObjectiveDisplayed(ctl.LIBERATE_OBJECTIVE, true)
    else
        ctl.SetObjectiveDisplayed(ctl.LIBERATE_OBJECTIVE, false)
    endif
EndFunction

; ---------------------------------------------------------------- a held sector defended in 3D
; An attack that reaches the place where the player is waits for him (the DLL; sleeping or
; waiting there, the menu closes and wakes him). Outdoors he fights it with the garrison at
; the camp; inside the place he is called out, and if he stays in, the garrison fights it in
; rounds after a while (the DLL counts the ticks). Seen 2026-11-29: Faneuil Hall lost while he
; slept inside it, the fight settled within one jump of the clock.
Function CheckZoneDefense(DPLC:Controller ctl) global
    string woke = DPLC:Plugin.WokenFor()
    if woke != ""
        DPLC:Events.Note("You wake to gunfire: they are at " + woke + "!")
    endif
    if ctl.PZoneDefendOn
        FightZoneDefense(ctl)
        return
    endif
    int zone = DPLC:Plugin.ZoneAttackAtHand()
    if zone < 0
        ctl.PZoneDefendCalled = -1
        return
    endif
    string enemy = DPLC:Plugin.ZoneFaction(zone)
    if !ctl.PTickOutdoors
        if ctl.PZoneDefendCalled != zone
            ctl.PZoneDefendCalled = zone
            DPLC:Events.Note("The " + enemy + " are at " + DPLC:Plugin.ZoneName(zone) + "! Get out there.")
        endif
        return
    endif
    ; the garrison's camp first (put up by the held-sector pass): the fight starts round it, with
    ; our men, after a few ticks at most (2026-12-06: it started round the player alone)
    if ctl.PHeldShown != zone && DPLC:Plugin.ZoneGarrison(zone) >= 1.0 && DPLC:Plugin.MemoInt("defendWait", 0) < 3
        DPLC:Plugin.SetMemoInt("defendWait", DPLC:Plugin.MemoInt("defendWait", 0) + 1)
        return
    endif
    DPLC:Plugin.SetMemoInt("defendWait", 0)
    Actor player = DPLC:WorldData.Me(ctl)
    ObjectReference center = ZoneDefenseCenter(ctl, zone, player)
    if !center || !DPLC:Plugin.DefendZone(zone)
        return
    endif
    int n = Math.Ceiling(DPLC:Plugin.ZoneAttackers(zone))
    if n < ctl.ATTACKERS_MIN
        n = ctl.ATTACKERS_MIN
    elseif n > ctl.ATTACKERS_MAX
        n = ctl.ATTACKERS_MAX
    endif
    ctl.PZoneDefendZone = zone
    ctl.PZoneDefendBroken = false
    ctl.PZoneDefendCalled = -1
    ; they come from their own side and walk in on the camp
    ctl.PZoneDefendAttackers = DPLC:MoraleAndCrowd.SpawnGroup(ctl, center, enemy, n, DPLC:MoraleAndCrowd.SideOfHome(ctl, center, enemy), 2000.0, 2400.0, player)
    if (enemy == "institute" || enemy == "synths") && !DPLC:Plugin.FactionDestroyed(enemy)
        TriggerRelayFX(ctl.PZoneDefendAttackers)
    endif
    ctl.PZoneDefendOn = true
    DPLC:Plugin.NoteDiagnostic("Sector defense in 3D: " + DPLC:Plugin.ZoneName(zone) + ", " + ctl.PZoneDefendAttackers.Length + " of the " + enemy)
    DPLC:Events.Note("The " + enemy + " are attacking " + DPLC:Plugin.ZoneName(zone) + "!")
EndFunction

; The camp's middle when it stands for this sector, else the player (no camp: no garrison there).
ObjectReference Function ZoneDefenseCenter(DPLC:Controller ctl, int aiZone, Actor akPlayer) global
    ObjectReference anchor = ctl.PHeldAnchor
    if ctl.PHeldShown == aiZone && anchor
        return anchor
    endif
    return akPlayer
EndFunction

Function FightZoneDefense(DPLC:Controller ctl) global
    int zone = ctl.PZoneDefendZone
    if !DPLC:Plugin.ZoneUnderAttack(zone)
        EndZoneDefense(ctl)  ; settled meanwhile (withdrawn, lost, the sim)
        return
    endif
    Actor[] attackers = ctl.PZoneDefendAttackers
    string enemy = DPLC:Plugin.ZoneFaction(zone)
    Actor player = DPLC:WorldData.Me(ctl)
    ObjectReference center = ZoneDefenseCenter(ctl, zone, player)
    bool broken = ctl.PZoneDefendBroken
    if !broken && attackers.Length > 0 && DPLC:MoraleAndCrowd.GroupShouldBreak(ctl, attackers, enemy, false)
        broken = true
        ctl.PZoneDefendBroken = true
        DPLC:MoraleAndCrowd.BreakGroup(ctl, attackers, ctl.FLEE_DEFENSE, center, DPLC:MoraleAndCrowd.SideOfHome(ctl, center, enemy), enemy == "gunners")
        DPLC:MoraleAndCrowd.AnnounceBreak(ctl, enemy, false)
    endif
    int alive = DPLC:MoraleAndCrowd.StillFighting(ctl, attackers, center, broken, ctl.FLEE_DEFENSE)
    if alive == 0
        if broken
            DPLC:MoraleAndCrowd.CountEscapees(ctl, attackers, center, enemy)
        endif
        float lost = 0.0
        if ctl.PHeldShown == zone
            lost = DPLC:MoraleAndCrowd.DeadIn(ctl, ctl.PHeldMen) as float
        endif
        DPLC:Plugin.ResolveZoneBattle(zone, true, lost)  ; ZoneHeld follows
        DPLC:Plugin.NoteDiagnostic("Sector defense in 3D won: " + DPLC:Plugin.ZoneName(zone) + ", " + (lost as int) + " of ours dead")
        EndZoneDefense(ctl)
        return
    endif
    ; left the sector (or went inside) during the fight: the garrison fights the rest in rounds
    bool left = !ctl.PTickOutdoors
    if !left
        float[] area = DPLC:Plugin.ZoneArea(zone)
        left = area.Length >= 3 && DPLC:WorldData.PlayerDist(ctl, area[0], area[1]) > area[2] + 1500.0
    endif
    if left
        float share = 0.0
        if attackers.Length > 0
            share = DPLC:MoraleAndCrowd.DeadIn(ctl, attackers) as float / attackers.Length as float
        endif
        DPLC:Plugin.LeaveZoneDefense(zone, share)
        DPLC:Events.Note("You left " + DPLC:Plugin.ZoneName(zone) + ". The garrison fights on.")
        EndZoneDefense(ctl)
    endif
EndFunction

Function EndZoneDefense(DPLC:Controller ctl) global
    Actor[] attackers = ctl.PZoneDefendAttackers
    int k = 0
    while k < attackers.Length
        if attackers[k]
            attackers[k].Delete()  ; dead or alive: no save bloat
        endif
        k += 1
    endwhile
    ctl.PZoneDefendAttackers = new Actor[0]
    ctl.PZoneDefendOn = false
    ctl.PZoneDefendBroken = false
    ctl.PZoneDefendZone = -1
EndFunction

Function StartDefense(DPLC:Controller ctl, string asNode, Location akLoc, bool abForce = false) global
    if !abForce && ctl.PDefendNode != "" && ctl.PDefendNode != asNode && DPLC:Plugin.SettlementUnderAttack(ctl.PDefendNode)
        DPLC:Events.Note("We are defending " + DPLC:Plugin.NodeName(ctl.PDefendNode) + ". Hold your positions!")
        return
    endif
    ObjectReference workshop = DPLC:WorldData.NodeRef(ctl, asNode)
    ReferenceAlias target = ctl.GetAlias(ctl.DEFEND_TARGET_ALIAS) as ReferenceAlias
    LocationAlias where = ctl.GetAlias(ctl.DEFEND_LOCATION_ALIAS) as LocationAlias
    if !workshop || !target || !where
        return
    endif
    ctl.PDefendNode = asNode
    ctl.PDefendEngaged = false
    target.ForceRefTo(workshop)
    if akLoc
        where.ForceLocationTo(akLoc)
    endif
    DPLC:Plugin.SetAliasText(ctl, ctl.DEFEND_LOCATION_ALIAS, akLoc)
    ctl.SetObjectiveCompleted(ctl.DEFEND_OBJECTIVE, false)
    ctl.SetObjectiveFailed(ctl.DEFEND_OBJECTIVE, false)
    ctl.SetObjectiveDisplayed(ctl.DEFEND_OBJECTIVE, true, true)
EndFunction

Function CheckDefenseHere(DPLC:Controller ctl) global
    if ctl.PDefendEngaged
        return
    endif
    Location here = DPLC:WorldData.Me(ctl).GetCurrentLocation()
    if !here || (here == ctl.PDefendScanAt && !ctl.PDefendRescan)
        return
    endif
    ctl.PDefendScanAt = here
    ctl.PDefendRescan = false
    string defending = ctl.PDefendNode  ; read once (each ctl.X is a call)
    int count = DPLC:Plugin.DestinationCount("")
    int i = 0
    while i < count
        string node = DPLC:Plugin.DestinationAt("", i)
        if node != defending && DefenseOn(ctl, node) && DPLC:Plugin.LocationWithin(here, DPLC:WorldData.NodeLocation(ctl, node))
            DPLC:Plugin.NoteDiagnostic("Player is at " + node + " under attack: defending it")
            StartDefense(ctl, node, DPLC:WorldData.NodeLocation(ctl, node), true)
            return
        endif
        i += 1
    endwhile
EndFunction

bool Function DefenseOn(DPLC:Controller ctl, string asNode) global
    return DPLC:Plugin.SettlementUnderAttack(asNode) || DPLC:Plugin.SettlementBattle(asNode) > 0
EndFunction

Function CheckDefense(DPLC:Controller ctl) global
    CheckDefenseHere(ctl)
    if ctl.PDefendNode == ""
        return
    endif
    if !DefenseOn(ctl, ctl.PDefendNode)
        if !ctl.PDefendEngaged
            return  ; the settlement event (held / fallen) ends it
        endif
        EndDefense(ctl)
        return
    endif
    bool here = DPLC:Plugin.LocationWithin(DPLC:WorldData.Me(ctl).GetCurrentLocation(), DPLC:WorldData.NodeLocation(ctl, ctl.PDefendNode))
    if !ctl.PDefendEngaged
        if here
            StartDefenseFight(ctl)
        endif
        return
    endif
    ObjectReference workshop = DPLC:WorldData.NodeRef(ctl, ctl.PDefendNode)
    string enemy = DPLC:Plugin.SettlementEnemy(ctl.PDefendNode)
    UpdateDefenseMorale(ctl, workshop, enemy)
    int dead = DPLC:MoraleAndCrowd.DeadIn(ctl, ctl.PDefendAttackers)
    int alive = DPLC:MoraleAndCrowd.StillFighting(ctl, ctl.PDefendAttackers, workshop, ctl.PDefendBroken, ctl.FLEE_DEFENSE)
    if alive == 0
        if ctl.PDefendBroken
            DPLC:MoraleAndCrowd.CountEscapees(ctl, ctl.PDefendAttackers, workshop, enemy)
        endif
        if ctl.PDefendBattle > 0
            DPLC:Plugin.ResolveBattle3D(ctl.PDefendBattle, 0.0, ctl.PDefendBattleEnemy, 1)  ; won: the battle ends, SettlementHeld follows
            ctl.PDefendBattle = 0
        else
            DPLC:Plugin.ResolveSettlementBattle(ctl.PDefendNode, true)  ; SettlementHeld follows
        endif
    elseif !here
        ; Left during the fight: the simulation fights the rest.
        float share = 0.0
        if ctl.PDefendAttackers.Length > 0
            share = dead as float / ctl.PDefendAttackers.Length as float
        endif
        if ctl.PDefendBattle > 0
            DPLC:Plugin.ResolveBattle3D(ctl.PDefendBattle, 0.0, ctl.PDefendBattleEnemy * share, 0)  ; the rounds go on
            ctl.PDefendBattle = 0
        else
            DPLC:Plugin.DamageAttackers(ctl.PDefendNode, share)
            DPLC:Plugin.PlayerDefendsSettlement(ctl.PDefendNode, false)
        endif
        DeleteDefenseSpawns(ctl, true)
        ctl.PDefendEngaged = false
    endif
EndFunction

Function StartDefenseFight(DPLC:Controller ctl) global
    ObjectReference workshop = DPLC:WorldData.NodeRef(ctl, ctl.PDefendNode)
    if !workshop || !workshop.Is3DLoaded()
        if !ctl.PDefendDiagDone
            ctl.PDefendDiagDone = true
            DPLC:Plugin.NoteDiagnostic("Defense of " + ctl.PDefendNode + " waits: workbench found " + (workshop != None) + ", loaded false")
        endif
        return  ; next tick, once the cell is loaded
    endif
    ctl.PDefendDiagDone = false
    string enemy = DPLC:Plugin.SettlementEnemy(ctl.PDefendNode)
    ActorBase base = DPLC:MoraleAndCrowd.EnemyBase(ctl, enemy)
    DPLC:Plugin.NoteDiagnostic("Defense of " + ctl.PDefendNode + " starts: " + enemy)
    int n = 0
    ctl.PDefendBattle = 0
    if DPLC:Plugin.SettlementUnderAttack(ctl.PDefendNode)
        n = Math.Ceiling(DPLC:Plugin.SettlementAttackers(ctl.PDefendNode))
        DPLC:Plugin.PlayerDefendsSettlement(ctl.PDefendNode, true)
    else
        ; already fought in rounds: the rounds wait while the player fights it here
        int battle = DPLC:Plugin.SettlementBattle(ctl.PDefendNode)
        float[] st = DPLC:Plugin.BattleState(battle)
        if battle <= 0 || st.Length < 5 || !DPLC:Plugin.TakeBattle3D(battle)
            DPLC:Plugin.NoteDiagnostic("Defense of " + ctl.PDefendNode + ": its battle could not be taken")
            return
        endif
        ctl.PDefendBattle = battle
        ctl.PDefendBattleEnemy = st[4]
        n = Math.Ceiling(st[4])
    endif
    if n < ctl.ATTACKERS_MIN
        n = ctl.ATTACKERS_MIN
    elseif n > ctl.ATTACKERS_MAX
        n = ctl.ATTACKERS_MAX
    endif
    ctl.PDefendEngaged = true
    ctl.PDefendBroken = false
    ctl.PDefendWaveCalled = false
    ctl.PDefendWave2 = 0
    ctl.PDefendAllies = new Actor[0]
    if enemy == "gunners" && n >= 4
        ctl.PDefendWave2 = n / 3  ; held back: the leader radios for them
        n -= ctl.PDefendWave2
    endif
    ; They come from outside, from their own sector's side.
    ; Seen in game 2026-11-13 (Warwick): they appeared in plain view. Now farther out, and
    ; they walk in.
    ctl.PDefendAttackers = DPLC:MoraleAndCrowd.SpawnGroup(ctl, workshop, enemy, n, DPLC:MoraleAndCrowd.SideOfHome(ctl, workshop, enemy), 2000.0, 2400.0, DPLC:WorldData.Me(ctl))
    if (enemy == "institute" || enemy == "synths") && !DPLC:Plugin.FactionDestroyed(enemy)
        TriggerRelayFX(ctl.PDefendAttackers)
    endif
    DPLC:Events.Note("The " + enemy + " are attacking " + DPLC:Plugin.NodeName(ctl.PDefendNode) + "! Move to defend!")
EndFunction

Function UpdateDefenseMorale(DPLC:Controller ctl, ObjectReference akWorkshop, string asEnemy) global
    if !akWorkshop || ctl.PDefendAttackers.Length == 0
        return
    endif
    bool leaderDown = asEnemy == "gunners" && ctl.PDefendAttackers[0] && ctl.PDefendAttackers[0].IsDead()
    ; Seen 2026-11-13 (Warwick): the second wave came after the first had broken and was
    ; dead, which read as a respawn. A broken group calls no one.
    if !ctl.PDefendBroken && !ctl.PDefendWaveCalled && ctl.PDefendWave2 > 0 && !leaderDown && DPLC:MoraleAndCrowd.DeadIn(ctl, ctl.PDefendAttackers) * 2 >= ctl.PDefendAttackers.Length
        ctl.PDefendWaveCalled = true
        Actor[] more = DPLC:MoraleAndCrowd.SpawnGroup(ctl, akWorkshop, asEnemy, ctl.PDefendWave2, DPLC:MoraleAndCrowd.SideOfHome(ctl, akWorkshop, asEnemy), 4000.0, 5000.0, DPLC:WorldData.Me(ctl), ctl.PDefendAttackers.Length)
        int k = 0
        while k < more.Length
            ctl.PDefendAttackers.Add(more[k])
            k += 1
        endwhile
        DPLC:Events.Note("Enemy transmission intercepted: a second Gunner wave is approaching!")
    endif
    if !ctl.PDefendBroken && (leaderDown || ((ctl.PDefendWaveCalled || ctl.PDefendWave2 == 0) && DPLC:MoraleAndCrowd.GroupShouldBreak(ctl, ctl.PDefendAttackers, asEnemy, false)))
        ctl.PDefendBroken = true
        DPLC:MoraleAndCrowd.BreakGroup(ctl, ctl.PDefendAttackers, ctl.FLEE_DEFENSE, akWorkshop, DPLC:MoraleAndCrowd.SideOfHome(ctl, akWorkshop, asEnemy), asEnemy == "gunners")
        DPLC:MoraleAndCrowd.AnnounceBreak(ctl, asEnemy, leaderDown)
    endif
EndFunction

Function DeleteDefenseSpawns(DPLC:Controller ctl, bool abNow = false) global
    int k = 0
    while k < ctl.PDefendAttackers.Length
        if ctl.PDefendAttackers[k]
            ctl.PDefendAttackers[k].Delete()  ; dead or alive: no save bloat
        endif
        k += 1
    endwhile
    ctl.PDefendAttackers = new Actor[0]
    Actor[] allies = ctl.PDefendAllies
    k = 0
    while allies && k < allies.Length
        Actor a = allies[k]
        if a
            if abNow
                if !a.IsDead()
                    DPLC:Plugin.UnregisterSoldier3D(a)
                endif
                a.DisableNoWait()
                a.Delete()
            else
                DPLC:Battle3D.Linger(ctl, a)
            endif
        endif
        k += 1
    endwhile
    ctl.PDefendAllies = new Actor[0]
EndFunction

Function EndDefense(DPLC:Controller ctl) global
    DeleteDefenseSpawns(ctl)
    ctl.PDefendEngaged = false
    ctl.PDefendNode = ""
    ctl.PDefendBattle = 0
    ReferenceAlias target = ctl.GetAlias(ctl.DEFEND_TARGET_ALIAS) as ReferenceAlias
    if target
        target.Clear()
    endif
EndFunction

Function OnSettlementAttacked(DPLC:Controller ctl, int i, string asNode, string asName) global
    if !DPLC:Plugin.SettlementUnderAttack(asNode)
        return  ; already settled (withdrawn, or fought while waiting): its own event reports it
    endif
    ctl.PDefendRescan = true  ; the player may already be standing in it
    string scouts = DPLC:Plugin.EventNote(i)
    if scouts != ""
        DPLC:Events.Note(scouts)  ; the enemy's plan, seen coming
    endif
    float hours = DPLC:Plugin.EventHoldHours(i)
    if !ctl.DPLC_ZoneAttackMenu
        DPLC:Events.Note("Attack on " + asName + " in " + (hours as int) + " h.")
        return
    endif
    float chance = DPLC:Plugin.EventWinChance(i) * 100.0
    if UI.IsMenuOpen(ctl.WINDOW_MENU)
        if !ctl.PPendingSettleAttacks
            ctl.PPendingSettleAttacks = new string[0]
            ctl.PPendingSettleChances = new float[0]
            ctl.PPendingSettleHours = new float[0]
        endif
        if ctl.PPendingSettleAttacks.Find(asNode) < 0
            ctl.PPendingSettleAttacks.Add(asNode)
            ctl.PPendingSettleChances.Add(chance)
            ctl.PPendingSettleHours.Add(hours)
        endif
        DPLC:CommandWindow.WindowToast(ctl, "Attack on " + asName + "!")
        return
    endif
    ShowSettleAttackPrompt(ctl, asNode, chance, hours)
EndFunction

Function ShowSettleAttackPrompt(DPLC:Controller ctl, string asNode, float afChance, float afHours) global
    if !ctl.DPLC_ZoneAttackMenu || !DPLC:Plugin.SettlementUnderAttack(asNode)
        return
    endif
    LocationAlias sector = ctl.GetAlias(ctl.WAR_SECTOR_ALIAS) as LocationAlias
    Location loc = DPLC:WorldData.NodeLocation(ctl, asNode)
    if sector && loc
        sector.ForceLocationTo(loc)
    endif
    DPLC:Plugin.SetAliasText(ctl, ctl.WAR_SECTOR_ALIAS, loc)
    if ctl.DPLC_ZoneAttackMenu.Show(afChance, afHours) == 1
        DPLC:Plugin.WithdrawSettlement(asNode)  ; SettlementOccupied (withdrawn) follows
    else
        StartDefense(ctl, asNode, loc)
    endif
EndFunction

; Defer modal popups while DPLCMenu is up so MessageBoxMenu cannot open behind it and trap input.
Function QueueBox(DPLC:Controller ctl, string asText) global
    if asText == ""
        return
    endif
    if !ctl.PPendingBoxes
        ctl.PPendingBoxes = new string[0]
    endif
    ctl.PPendingBoxes.Add(asText)
EndFunction

Function FlushPendingPopups(DPLC:Controller ctl) global
    if UI.IsMenuOpen(ctl.WINDOW_MENU) || Utility.IsInMenuMode()
        return
    endif
    while ctl.PPendingBoxes && ctl.PPendingBoxes.Length > 0
        if UI.IsMenuOpen(ctl.WINDOW_MENU)
            return
        endif
        string msg = ctl.PPendingBoxes[0]
        ctl.PPendingBoxes.Remove(0)
        Debug.MessageBox(msg)
    endwhile
    while ctl.PPendingZoneAttacks && ctl.PPendingZoneAttacks.Length > 0
        if UI.IsMenuOpen(ctl.WINDOW_MENU)
            return
        endif
        int zone = ctl.PPendingZoneAttacks[0]
        float chance = 50.0
        float hours = 1.0
        if ctl.PPendingZoneChances && ctl.PPendingZoneChances.Length > 0
            chance = ctl.PPendingZoneChances[0]
            ctl.PPendingZoneChances.Remove(0)
        endif
        if ctl.PPendingZoneHours && ctl.PPendingZoneHours.Length > 0
            hours = ctl.PPendingZoneHours[0]
            ctl.PPendingZoneHours.Remove(0)
        endif
        ctl.PPendingZoneAttacks.Remove(0)
        ShowZoneAttackPrompt(ctl, zone, chance, hours)
    endwhile
    while ctl.PPendingSettleAttacks && ctl.PPendingSettleAttacks.Length > 0
        if UI.IsMenuOpen(ctl.WINDOW_MENU)
            return
        endif
        string node = ctl.PPendingSettleAttacks[0]
        float chance = 50.0
        float hours = 1.0
        if ctl.PPendingSettleChances && ctl.PPendingSettleChances.Length > 0
            chance = ctl.PPendingSettleChances[0]
            ctl.PPendingSettleChances.Remove(0)
        endif
        if ctl.PPendingSettleHours && ctl.PPendingSettleHours.Length > 0
            hours = ctl.PPendingSettleHours[0]
            ctl.PPendingSettleHours.Remove(0)
        endif
        ctl.PPendingSettleAttacks.Remove(0)
        ShowSettleAttackPrompt(ctl, node, chance, hours)
    endwhile
    if ctl.PPendingDailyReport && !UI.IsMenuOpen(ctl.WINDOW_MENU) && !DPLC:WorldData.Me(ctl).IsInCombat()
        ctl.PPendingDailyReport = false
        Debug.MessageBox(DPLC:Plugin.DailyReportText())
    endif
EndFunction

Function CheckOccupied(DPLC:Controller ctl) global
    if ctl.POccupiedNode == ""
        if DPLC:Plugin.OccupiedCount() <= 0
            return
        endif
        string nearNode = DPLC:Plugin.OccupiedNodeNear(ctl.PTickX, ctl.PTickY, ctl.OCCUPIED_NEAR)
        if nearNode != ""
            StartOccupierFight(ctl, nearNode)
        endif
        return
    endif
    Actor player = DPLC:WorldData.Me(ctl)
    Location here = player.GetCurrentLocation()
    if ctl.POccupiedNode != ""
        if !DPLC:Plugin.LocationWithin(here, ctl.POccupyLoc) && DPLC:WorldData.PlayerDist(ctl, ctl.POccupyX, ctl.POccupyY) > ctl.OCCUPIED_NEAR + 1000.0
            EndOccupierFight(ctl)  ; left before it was over
            return
        endif
        ObjectReference bench = ctl.POccupyBench
        string enemy = ctl.POccupyEnemy
        ctl.POccupyTicks += 1
        if !ctl.POccupyBroken && bench && DPLC:MoraleAndCrowd.GroupShouldBreak(ctl, ctl.POccupierActors, enemy, enemy == "gunners")
            ctl.POccupyBroken = true
            DPLC:MoraleAndCrowd.BreakGroup(ctl, ctl.POccupierActors, ctl.FLEE_OCCUPIERS, bench, DPLC:MoraleAndCrowd.SideOfHome(ctl, bench, enemy), enemy == "gunners")
            DPLC:MoraleAndCrowd.AnnounceBreak(ctl, enemy, enemy == "gunners" && ctl.POccupierActors[0] && ctl.POccupierActors[0].IsDead())
        endif
        ; Measured 2026-11-13: ~450 ms a tick during this fight. The full check (each
        ; fighter's distance, sight, state) runs every other tick.
        int alive = 1
        if ctl.POccupyTicks % 2 == 0
            alive = DPLC:MoraleAndCrowd.StillFighting(ctl, ctl.POccupierActors, bench, ctl.POccupyBroken, ctl.FLEE_OCCUPIERS)
        endif
        if alive == 0
            if ctl.POccupyBroken
                DPLC:MoraleAndCrowd.CountEscapees(ctl, ctl.POccupierActors, bench, enemy)
            endif
            EndOccupierFight(ctl)  ; DamageOccupiers(1.0): SettlementLiberated follows
        elseif !ctl.PBreakoutRolled && (ctl.POccupierActors.Length - alive) * 2 >= ctl.POccupierActors.Length
            RollBreakout(ctl)
        endif
        ; Seen in game 2026-11-11: an uprising that began while the player was already
        ; there (the console, or the off-screen roll) never raised the barricade: it was
        ; only raised when he arrived during one. Now it goes up as soon as they rise.
        if bench && !ctl.PBarricadeTried && (!ctl.PBarricadePieces || ctl.PBarricadePieces.Length == 0) && DPLC:Plugin.SettlementUprisingUnderWay(ctl.POccupiedNode)
            ctl.PBarricadeTried = true
            ctl.PBreakoutRolled = true
            FreeCaptives(ctl)
            ctl.PBarricaders = SettlersOf(ctl, bench)
            RaiseBarricade(ctl, bench, enemy)
            DPLC:Events.Note("The settlers of " + DPLC:Plugin.NodeName(ctl.POccupiedNode) + " rise!")
        endif
        if ctl.PBarricaders && ctl.PBarricaders.Length > 0
            HoldBarricade(ctl, ctl.PBarricaders, ctl.POccupierActors)
        endif
        return
    endif
EndFunction

Function SpawnLiberators(DPLC:Controller ctl, string asNode) global
    ctl.POccupyAllies = new Actor[0]
    float ours = 0.0
    int[] ids = DPLC:Plugin.BattleIds()
    int i = 0
    while i < ids.Length && ours < 1.0
        if DPLC:Plugin.BattlePlace(ids[i]) == asNode
            float[] s = DPLC:Plugin.BattleState(ids[i])
            if s.Length >= 6
                ours = s[3]
            endif
        endif
        i += 1
    endwhile
    int men = Math.Ceiling(ours)
    if men > ctl.LIBERATORS_MAX
        men = ctl.LIBERATORS_MAX
    endif
    ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(""), "Fallout4.esm") as ActorBase
    Actor player = DPLC:WorldData.Me(ctl)
    int k = 0
    while soldier && k < men
        Actor man = player.PlaceActorAtMe(soldier)
        if man
            man.MoveTo(player, Utility.RandomFloat(-500.0, 500.0), Utility.RandomFloat(-500.0, 500.0), 0.0)
            DPLC:Ground.Settle(man)
            ctl.POccupyAllies.Add(man)
        endif
        k += 1
    endwhile
    if ctl.POccupyAllies.Length > 0
        DPLC:Battle3D.StartFighting(ctl, ctl.POccupyAllies, ctl.POccupierActors)
        DPLC:Events.Note(ctl.POccupyAllies.Length + " of our men are with you.")
    endif
EndFunction

Function StartOccupierFight(DPLC:Controller ctl, string asNode) global
    ObjectReference workbench = DPLC:WorldData.NodeRef(ctl, asNode)
    if !workbench || !workbench.Is3DLoaded()
        if ctl.POccupyWaitLogged != asNode
            ctl.POccupyWaitLogged = asNode
            DPLC:Plugin.NoteDiagnostic("Occupier fight at " + asNode + " waits: workbench found " + (workbench != None) + ", loaded false")
        endif
        return  ; next tick, once the cell is loaded
    endif
    ctl.POccupyWaitLogged = ""
    float[] spot = DPLC:Plugin.NodePosition(asNode)
    if spot.Length >= 2
        ctl.POccupyX = spot[0]
        ctl.POccupyY = spot[1]
    endif
    DPLC:Plugin.NoteDiagnostic("Occupier fight starts at " + asNode)
    string enemy = DPLC:Plugin.SettlementEnemy(asNode)
    ActorBase base = DPLC:MoraleAndCrowd.EnemyBase(ctl, enemy)
    int n = Math.Ceiling(DPLC:Plugin.Occupiers(asNode))
    if n < ctl.OCCUPIERS_MIN
        n = ctl.OCCUPIERS_MIN
    elseif n > ctl.OCCUPIERS_MAX
        n = ctl.OCCUPIERS_MAX
    endif
    ctl.POccupiedNode = asNode
    ctl.POccupyBench = workbench
    ctl.POccupyLoc = DPLC:WorldData.NodeLocation(ctl, asNode)
    ctl.POccupyEnemy = enemy
    ctl.POccupyTicks = 0
    ctl.POccupierActors = new Actor[0]
    ; During an uprising the settlers are already fighting: only the turrets go off.
    bool uprising = DPLC:Plugin.SettlementUprisingUnderWay(asNode)
    ctl.PBreakoutRolled = uprising
    DPLC:Plugin.PlayerDefendsSettlement(asNode, true)  ; the sim waits (no uprising, or it pauses)
    LockUpSettlement(ctl, workbench, !uprising)
    int k = 0
    while k < n
        Actor a = workbench.PlaceActorAtMe(base)
        if a
            float angle = Utility.RandomFloat(0.0, 360.0)
            float dist = Utility.RandomFloat(400.0, 1500.0)
            a.MoveTo(workbench, dist * Math.Cos(angle), dist * Math.Sin(angle), 0.0)
            ctl.POccupierActors.Add(a)
        endif
        k += 1
    endwhile
    SpawnLiberators(ctl, asNode)
    if uprising
        DPLC:Events.Note("The settlers of " + DPLC:Plugin.NodeName(asNode) + " are fighting. Help them!")
        ctl.PBarricaders = SettlersOf(ctl, workbench)
        ctl.PBarricadeTried = true
        RaiseBarricade(ctl, workbench, enemy)
    else
        DPLC:Events.Note("The " + enemy + " hold " + DPLC:Plugin.NodeName(asNode) + ".")
    endif
EndFunction

Function EndOccupierFight(DPLC:Controller ctl) global
    int m = 0
    while ctl.POccupyAllies && m < ctl.POccupyAllies.Length
        DPLC:Battle3D.Linger(ctl, ctl.POccupyAllies[m])  ; they stay until out of sight
        m += 1
    endwhile
    ctl.POccupyAllies = new Actor[0]
    ctl.PBarricadeTried = false
    LowerBarricade(ctl)
    ctl.PBarricaders = new Actor[0]
    int dead = 0
    int k = 0
    while k < ctl.POccupierActors.Length
        if ctl.POccupierActors[k]
            if ctl.POccupierActors[k].IsDead() || ctl.POccupyBroken  ; those who ran count as gone
                dead += 1
            endif
            ctl.POccupierActors[k].Delete()  ; dead or alive: no save bloat
        endif
        k += 1
    endwhile
    ReleaseSettlement(ctl)
    DPLC:Plugin.PlayerDefendsSettlement(ctl.POccupiedNode, false)
    if ctl.POccupierActors.Length > 0 && dead > 0
        DPLC:Plugin.DamageOccupiers(ctl.POccupiedNode, dead as float / ctl.POccupierActors.Length as float)
    endif
    ctl.POccupierActors = new Actor[0]
    ctl.POccupiedNode = ""
    ctl.POccupyBroken = false
EndFunction

Function LockUpSettlement(DPLC:Controller ctl, ObjectReference akWorkbench, bool abSettlers) global
    ReleaseSettlement(ctl)  ; anything left from an earlier fight
    WorkshopScript ws = akWorkbench as WorkshopScript
    if !ws || !ws.WorkshopParent
        return
    endif
    ObjectReference[] linked = akWorkbench.GetRefsLinkedToMe(ws.WorkshopParent.WorkshopItemKeyword)
    Actor player = DPLC:WorldData.Me(ctl)
    int k = 0
    while k < linked.Length
        Actor a = linked[k] as Actor
        ; Measured 2026-11-13: 11.6 s to start the fight at Jamaica Plain. Settlers are
        ; checked only for what matters (a companion, already hidden), turrets not at all.
        if a && a != player
            if a as WorkshopNPCScript
                if abSettlers && !a.IsPlayerTeammate() && !a.IsDisabled()
                    a.Disable()
                    ctl.PCaptiveSettlers.Add(a)
                endif
            elseif a.SetUnconscious(true)
                ctl.PTurretsOff.Add(a)
            else
                a.Disable()
                ctl.PTurretsHidden.Add(a)
            endif
        endif
        k += 1
    endwhile
    DPLC:Plugin.NoteDiagnostic("Locked up at " + ctl.POccupiedNode + ": " + ctl.PCaptiveSettlers.Length + " settlers, turrets " + ctl.PTurretsOff.Length + " off, " + ctl.PTurretsHidden.Length + " hidden")
EndFunction

Function ReleaseSettlement(DPLC:Controller ctl) global
    FreeCaptives(ctl)
    int k = 0
    while ctl.PTurretsOff && k < ctl.PTurretsOff.Length
        if ctl.PTurretsOff[k]
            ctl.PTurretsOff[k].SetUnconscious(false)
        endif
        k += 1
    endwhile
    k = 0
    while ctl.PTurretsHidden && k < ctl.PTurretsHidden.Length
        if ctl.PTurretsHidden[k]
            ctl.PTurretsHidden[k].Enable()
        endif
        k += 1
    endwhile
    ctl.PTurretsOff = new Actor[0]
    ctl.PTurretsHidden = new Actor[0]
EndFunction

Actor[] Function SettlersOf(DPLC:Controller ctl, ObjectReference akWorkbench) global
    Actor[] out = new Actor[0]
    WorkshopScript ws = akWorkbench as WorkshopScript
    if !ws || !ws.WorkshopParent
        return out
    endif
    ObjectReference[] linked = akWorkbench.GetRefsLinkedToMe(ws.WorkshopParent.WorkshopItemKeyword)
    int k = 0
    while k < linked.Length && out.Length < 64
        Actor a = linked[k] as Actor
        if a && (a as WorkshopNPCScript) && !a.IsDead() && !a.IsDisabled() && !a.IsPlayerTeammate()
            out.Add(a)
        endif
        k += 1
    endwhile
    return out
EndFunction

Function FreeCaptives(DPLC:Controller ctl) global
    int k = 0
    while ctl.PCaptiveSettlers && k < ctl.PCaptiveSettlers.Length
        if ctl.PCaptiveSettlers[k]
            ctl.PCaptiveSettlers[k].Enable()
        endif
        k += 1
    endwhile
    ctl.PCaptiveSettlers = new Actor[0]
EndFunction

Function RollBreakout(DPLC:Controller ctl) global
    ctl.PBreakoutRolled = true
    if !ctl.PCaptiveSettlers || ctl.PCaptiveSettlers.Length == 0
        return
    endif
    float happiness = 50.0
    WorkshopScript ws = DPLC:WorldData.NodeRef(ctl, ctl.POccupiedNode) as WorkshopScript
    if ws && ws.WorkshopParent
        WorkshopParentScript wp = ws.WorkshopParent
        happiness = ws.GetValue(wp.WorkshopRatings[wp.WorkshopRatingHappiness].resourceValue)
    endif
    float chance = ctl.BREAKOUT_BASE + (happiness - 50.0) / 100.0
    Faction minutemen = Game.GetFormFromFile(ctl.MINUTEMEN_FACTION, "Fallout4.esm") as Faction
    int allies = DPLC:Plugin.AlliesNear(minutemen, DPLC:WorldData.Me(ctl), ctl.ALLY_RADIUS)
    if allies > 0
        chance += ctl.BREAKOUT_MINUTEMEN
    endif
    if chance < 0.05
        chance = 0.05
    elseif chance > 0.9
        chance = 0.9
    endif
    bool out = Utility.RandomFloat(0.0, 1.0) < chance
    DPLC:Plugin.NoteDiagnostic("Breakout at " + ctl.POccupiedNode + ": happiness " + happiness + ", Minutemen " + allies + " (faction found " + (minutemen != None) + "), chance " + chance + ", " + out)
    if out
        ; A break-out is not an uprising: they just join the fight (the barricade goes up
        ; only when the settlers rise by themselves).
        Actor[] freed = new Actor[0]
        DPLC:Battle3D.AddAll(ctl, freed, ctl.PCaptiveSettlers)
        FreeCaptives(ctl)
        DPLC:Battle3D.StartFighting(ctl, freed, ctl.POccupierActors)
        DPLC:Events.Note("The settlers broke out and joined the fight!")
    endif
EndFunction

Function CheckSweep(DPLC:Controller ctl) global
    if DPLC:Plugin.SweepPendingCount() <= 0
        ctl.PSweepActive = ""
        return
    endif
    ; Seen in game 2026-11-13: raiders kept shooting from beyond the sweep's reach until
    ; the player walked right up. Sectors are swept every tick, wider; lairs every third.
    CheckZoneSweeps(ctl)
    ctl.PSweepTicks += 1
    if ctl.PSweepTicks < 3
        return
    endif
    ctl.PSweepTicks = 0
    float today = Utility.GetCurrentGameTime()
    int count = DPLC:Plugin.LairCount()
    int lairKilled = 0
    int i = 0
    while i < count && lairKilled < ctl.SWEEP_KILLS_PER_TICK
        string lair = DPLC:Plugin.LairAt(i)
        if DPLC:Plugin.LairNeedsSweep(lair)
            Location lairLoc = DPLC:WorldData.NodeLocation(ctl, lair)
            if !ctl.PSweepDiagDone
                ctl.PSweepDiagDone = true
                DPLC:Plugin.NoteDiagnostic("Sweep waiting: " + lair + ", location found " + (lairLoc != None) + ", active '" + ctl.PSweepActive + "'")
            endif
            int killed = 0
            if lairLoc
                killed = SweepNow(ctl, lairLoc, lair)
                lairKilled += killed
            endif
            if killed > 0
                if ctl.PSweepActive != lair
                    DPLC:Plugin.NoteDiagnostic("Sweep started: " + lair)
                endif
                ctl.PSweepActive = lair
                ctl.PSweepLastKillDay = today
            elseif ctl.PSweepActive == lair && today - ctl.PSweepLastKillDay >= ctl.SWEEP_DONE_DAYS
                if lairLoc
                    lairLoc.SetCleared(true)
                endif
                DPLC:Plugin.LairSwept(lair)
                DPLC:Plugin.NoteDiagnostic("Sweep done: " + lair)
                ctl.PSweepActive = ""
            endif
        endif
        i += 1
    endwhile
EndFunction

int Function SweepNow(DPLC:Controller ctl, Location akLair, string asLair = "") global
    int zone = ZoneOfLairNode(ctl, asLair)
    Faction who = None
    int[] ids = None
    if zone >= 0
        who = Game.GetFormFromFile(FactionFormOf(ctl, DPLC:Plugin.ZoneFaction(zone)), "Fallout4.esm") as Faction
        float[] area = DPLC:Plugin.ZoneArea(zone)
        if area.Length >= 3 && who
            float reach = area[2]
            if reach > ctl.LAIR_SWEEP_REACH
                reach = ctl.LAIR_SWEEP_REACH
            endif
            ids = DPLC:Plugin.SweepTargetsZone(area[0], area[1], reach, akLair, who)
        endif
    endif
    if !ids
        ids = DPLC:Plugin.SweepTargets(akLair, who)
    endif
    if ids.Length == 0
        return 0
    endif
    return KillAll(ctl, ActorsOf(ctl, ids), false, ctl.SWEEP_KILLS_PER_TICK)
EndFunction

int Function ZoneOfLairNode(DPLC:Controller ctl, string asLair) global
    if asLair == ""
        return -1
    endif
    int count = DPLC:Plugin.ZoneCount()
    int i = 0
    while i < count
        if DPLC:Plugin.ZoneLair(i) == asLair
            return i
        endif
        i += 1
    endwhile
    return -1
EndFunction

Function CheckZoneSweeps(DPLC:Controller ctl) global
    if ctl.PZoneSweepTicks > 0
        ctl.PZoneSweepTicks -= 1
        return
    endif
    int[] zones = DPLC:Plugin.SweepZones()
    if zones.Length == 0
        return
    endif
    if !ctl.PZoneSweepLastKill || ctl.PZoneSweepLastKill.Length < 128
        ctl.PZoneSweepLastKill = new float[128]
    endif
    float today = Utility.GetCurrentGameTime()
    ; read once: each ctl.X is a call into the Controller
    float[] lastKill = ctl.PZoneSweepLastKill  ; the same array: written below
    float loaded = ctl.ZONE_SWEEP_LOADED
    float nearBy = ctl.ZONE_SWEEP_NEAR
    float doneDays = ctl.SWEEP_DONE_DAYS
    bool outdoors = ctl.PTickOutdoors
    Location hereLoc = None
    if !outdoors
        hereLoc = DPLC:WorldData.Me(ctl).GetCurrentLocation()
    endif
    int totalKilled = 0
    int i = 0
    int perTick = ctl.SWEEP_KILLS_PER_TICK
    while i < zones.Length && totalKilled < perTick
        int zone = zones[i]
        float[] area = DPLC:Plugin.ZoneArea(zone)
        Location loc = DPLC:HolotapeUI.ZoneLocation(ctl, zone)
        float away = 1000000000.0
        bool inReach = false
        if outdoors
            if area.Length >= 3
                away = DPLC:WorldData.PlayerDist(ctl, area[0], area[1]) - area[2]
                inReach = away <= loaded
            endif
        elseif hereLoc && loc && DPLC:Plugin.LocationWithin(hereLoc, loc)
            away = 0.0
            inReach = true
        endif
        if area.Length >= 3 && zone < 128 && inReach
            ; Single-pass union of faction around centre plus hostiles/turrets in Location.
            string facName = DPLC:Plugin.ZoneFaction(zone)
            Faction who = Game.GetFormFromFile(FactionFormOf(ctl, facName), "Fallout4.esm") as Faction
            int[] ids = DPLC:Plugin.SweepTargetsZone(area[0], area[1], area[2] * 1.5 + 1500.0, loc, who)
            DPLC:Plugin.PerfMark("SweepScan")
            int killed = 0
            if ids.Length > 0
                killed = KillAll(ctl, ActorsOf(ctl, ids), IsCreatureFaction(ctl, facName), perTick - totalKilled)
            endif
            totalKilled += killed
            if killed > 0
                if lastKill[zone] <= 0.0
                    DPLC:Plugin.NoteDiagnostic("Sweep started: zone " + DPLC:Plugin.ZoneName(zone))
                endif
                lastKill[zone] = today
            elseif away > nearBy
                ; loaded from afar: kills only; done is decided close by (all of it loaded)
            elseif lastKill[zone] > 0.0 && today - lastKill[zone] >= doneDays
                DPLC:Plugin.ZoneSwept(zone)
                lastKill[zone] = 0.0
                DPLC:Plugin.NoteDiagnostic("Sweep done: zone " + DPLC:Plugin.ZoneName(zone))
            elseif lastKill[zone] <= 0.0
                lastKill[zone] = today  ; nobody there now: count from here
            endif
        endif
        i += 1
    endwhile
    ; When nothing was swept this pass, throttle to every 5th tick (25 s): a held sector is
    ; looked at for a whole day after its last kill (seen 2026-11-29: Faneuil Hall asked every
    ; 3rd tick, 17-24 alive and none to kill, 40-80 ms each).
    if totalKilled == 0
        ctl.PZoneSweepTicks = 4
    endif
EndFunction

int Function FactionFormOf(DPLC:Controller ctl, string asFaction) global
    if asFaction == "gunners"
        return 0x00058303  ; GunnerFaction
    elseif asFaction == "supermutants"
        return 0x00058305  ; SuperMutantFaction
    elseif asFaction == "ghouls"
        return 0x00077C6C  ; FeralGhoulFaction
    elseif asFaction == "mirelurks"
        return 0x0002689D  ; MirelurkFaction
    elseif asFaction == "deathclaws"
        return 0x0001E722  ; DeathclawFaction
    elseif asFaction == "forged"
        return 0x0013101D  ; TheForgedFaction
    elseif asFaction == "cultists"
        return 0x0002FB84  ; ChildrenOfAtomFaction
    elseif asFaction == "synths"
        return 0x00083B31  ; SynthFaction
    elseif asFaction == "machines"
        return 0x00058304  ; RobotFaction
    elseif asFaction == "triggermen"
        return 0x00083AD0  ; TriggermanFaction
    elseif asFaction == "brotherhood"
        return 0x0005DE41  ; BrotherhoodofSteelFaction
    elseif asFaction == "railroad"
        return 0x000994F6  ; RailroadFaction
    elseif asFaction == "institute"
        return 0x00083B31  ; SynthFaction: the Institute's people out in the Commonwealth are its synths
    elseif asFaction == "critters"
        return 0x00022B31  ; CreatureFaction
    endif
    return 0x0001CBED  ; RaiderFaction
EndFunction

; aiMaxKills > 0: at most that many this call (a sweep that runs again next tick); the rest
; wait. Seen 2026-11-28: the game crashed in Havok (creating bodies) one tick after an indoor
; sweep killed 8 at once, some of them disabled (lying in wait): they would have been enabled
; dead together, many ragdolls at once. So one lying in wait is never killed (it is out of the
; world; if it wakes, the next sweep finds it standing) and a sweep kills a few a tick.
int Function KillAll(DPLC:Controller ctl, Actor[] targets, bool abTakeAway = false, int aiMaxKills = -1) global
    if targets.Length == 0
        return 0
    endif
    Keyword feral = Game.GetFormFromFile(0x0006B4F2, "Fallout4.esm") as Keyword  ; ActorTypeFeralGhoul
    DPLC:Plugin.NoteDiagnostic("Sweep got: " + targets.Length)  ; the list reached Papyrus
    int killed = 0
    int k = 0
    ActorValue temper = Game.GetAggressionAV()
    ActorValue nerve = Game.GetConfidenceAV()
    int asleepLeft = 0
    while k < targets.Length && (aiMaxKills <= 0 || killed < aiMaxKills)
        Actor a = targets[k]
        bool asleep = a && a.IsDisabled()  ; lying in wait for a trigger: left as it is
        bool calmed = a && !a.IsInCombat() && a.GetValue(temper) <= 0.0 && a.GetValue(nerve) <= 0.0
        if asleep
            asleepLeft += 1
        elseif a && !a.IsDead() && !calmed  ; captives and workers stay (Aggression=0 and Confidence=0)
            ; Seen 2026-11-11 and 2026-11-12: the game crashed while a sweep killed feral
            ; ghouls at Lexington and Kendall (DPLC.log stopped before "Sweep killed"),
            ; never with raiders. Ghouls there lie in ambush furniture; one using
            ; furniture is taken away (disabled) instead of killed.
            DPLC:Plugin.NoteDiagnostic("Sweep step: " + a.GetFormID())  ; a crash here names the actor
            if abTakeAway || a.GetSitState() != 0 || a.HasKeyword(feral)  ; creatures: always taken away
                a.Disable()
                ; one with an enable parent cannot be disabled (seen 2026-11-20 at Andrew
                ; Station: the same ones were "swept" every tick and the sweep never ended)
                if !a.IsDisabled()
                    a.Kill()
                endif
            else
                a.Kill()
            endif
            killed += 1
        endif
        k += 1
    endwhile
    if killed > 0 || asleepLeft > 0  ; 2026-11-11: a crash came right after a sweep; tells whether Kill() finished
        DPLC:Plugin.NoteDiagnostic("Sweep killed " + killed + ", left " + asleepLeft + " lying in wait, " + (targets.Length - k) + " for the next tick")
    endif
    return killed
EndFunction

bool Function IsCreatureFaction(DPLC:Controller ctl, string asFaction) global
    return asFaction == "ghouls" || asFaction == "mirelurks" || asFaction == "deathclaws"
EndFunction

Function RaiseBarricade(DPLC:Controller ctl, ObjectReference akBench, string asEnemy) global
    if !akBench
        return
    endif
    ctl.PBarricadeAnchor = DPLC:WorldData.SetMarker(ctl, ctl.PBarricadeAnchor)
    if !ctl.PBarricadeAnchor
        return
    endif
    float side = DPLC:MoraleAndCrowd.SideOfHome(ctl, akBench, asEnemy)
    ctl.PBarricadeAnchor.SetPosition(akBench.GetPositionX() + 500.0 * Math.Sin(side), akBench.GetPositionY() + 500.0 * Math.Cos(side), akBench.GetPositionZ())
    DPLC:Ground.Settle(ctl.PBarricadeAnchor)
    ctl.PBarricadeAnchor.SetAngle(0.0, 0.0, side)
    ctl.PBarricadePieces = new ObjectReference[0]
    ctl.PSettlersCharged = false
    ; The owner's picture: a street barricade of junk, not a line of concrete blocks.
    ; Front row: settler-built junk walls and trash piles across the occupiers' way, with
    ; gaps; behind them sandbags and brick rubble to fire from.
    int[] forms = new int[9]
    forms[0] = 0x001B4ABA  ; workshop_JunkWall01A
    forms[1] = 0x001C9AF1  ; TrashPileWall03_Gravel
    forms[2] = 0x001D15DF  ; JunkWall04
    forms[3] = 0x001B4ABB  ; workshop_JunkWall02
    forms[4] = 0x001D15E1  ; JunkWall05
    forms[5] = 0x00072A0C  ; sandbags (second row)
    forms[6] = 0x0024612A  ; DebrisPileLargeBrick01noAlpha
    forms[7] = 0x00072A0C
    forms[8] = 0x0024612B  ; DebrisPileLargeBrick02noAlpha
    int k = 0
    while k < forms.Length
        Form base = Game.GetFormFromFile(forms[k], "Fallout4.esm")
        if base
            ObjectReference piece = ctl.PBarricadeAnchor.PlaceAtMe(base)
            if piece
                float across = (k - 2) * 260.0  ; front row, with gaps
                float back = 0.0
                if k >= 5
                    across = (k - 6.5) * 300.0
                    back = -220.0  ; the row behind, on our side
                endif
                piece.MoveTo(ctl.PBarricadeAnchor, across * Math.Cos(side) + back * Math.Sin(side), -across * Math.Sin(side) + back * Math.Cos(side), 0.0)
                DPLC:Ground.Settle(piece, false)  ; on the ground, never on water
                piece.SetAngle(0.0, 0.0, side)
                ctl.PBarricadePieces.Add(piece)
            endif
        endif
        k += 1
    endwhile
    ReferenceAlias spot = ctl.GetAlias(ctl.BARRICADE_SPOT_ALIAS) as ReferenceAlias
    if spot
        spot.ForceRefTo(ctl.PBarricadeAnchor)
    endif
    DPLC:Events.Note("The settlers throw up a barricade!")
EndFunction

Function ReleaseBarricaders(DPLC:Controller ctl) global
    RefCollectionAlias holders = ctl.GetAlias(ctl.BARRICADERS_ALIAS) as RefCollectionAlias
    if !holders
        return
    endif
    int k = holders.GetCount()
    while k > 0
        k -= 1
        Actor a = holders.GetAt(k) as Actor
        holders.RemoveRef(holders.GetAt(k))
        if a
            a.EvaluatePackage()
        endif
    endwhile
EndFunction

Function HoldBarricade(DPLC:Controller ctl, Actor[] akSettlers, Actor[] akOccupiers) global
    if !ctl.PBarricadeAnchor || ctl.PBarricadePieces.Length == 0
        return
    endif
    if !ctl.PSettlersCharged && akOccupiers.Length > 0 && DPLC:MoraleAndCrowd.DeadIn(ctl, akOccupiers) * 4 >= akOccupiers.Length * 3
        ctl.PSettlersCharged = true
        ReleaseBarricaders(ctl)
        DPLC:Battle3D.StartFighting(ctl, akSettlers, akOccupiers)
        DPLC:Events.Note("The settlers charge out from the barricade!")
        return
    endif
    if ctl.PSettlersCharged
        return
    endif
    if ctl.PBarricadeHeldCount == akSettlers.Length
        return  ; all handed to the package already
    endif
    RefCollectionAlias holders = ctl.GetAlias(ctl.BARRICADERS_ALIAS) as RefCollectionAlias
    if holders  ; CK part M: the package holds them there
        int h = 0
        while h < akSettlers.Length
            Actor held = akSettlers[h]
            if held && !held.IsDead() && holders.Find(held) < 0
                holders.AddRef(held)
                held.EvaluatePackage()
            endif
            h += 1
        endwhile
        ctl.PBarricadeHeldCount = akSettlers.Length
        return
    endif
    Var[] args = new Var[2]
    args[0] = ctl.PBarricadeAnchor
    args[1] = 1.0
    int k = 0
    while k < akSettlers.Length
        Actor s = akSettlers[k]
        if s && !s.IsDead() && s.GetDistance(ctl.PBarricadeAnchor) > 700.0
            s.CallFunctionNoWait("PathToReference", args)
        endif
        k += 1
    endwhile
EndFunction

Function LowerBarricade(DPLC:Controller ctl) global
    ctl.PBarricadeHeldCount = -1
    ReleaseBarricaders(ctl)
    ReferenceAlias spot = ctl.GetAlias(ctl.BARRICADE_SPOT_ALIAS) as ReferenceAlias
    if spot
        spot.Clear()
    endif
    int k = 0
    while ctl.PBarricadePieces && k < ctl.PBarricadePieces.Length
        if ctl.PBarricadePieces[k]
            ctl.PBarricadePieces[k].Disable()
            ctl.PBarricadePieces[k].Delete()
        endif
        k += 1
    endwhile
    ctl.PBarricadePieces = new ObjectReference[0]
EndFunction

Function CheckLairs(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    string lair = ""
    if ctl.PTickOutdoors
        lair = DPLC:Plugin.LairWithLootNear(ctl.PTickX, ctl.PTickY, ctl.LairScanRadius)
    elseif DPLC:Plugin.LairWithLootNear(ctl.PTickX, ctl.PTickY, 1000000000.0) != ""
        ; indoors, and some lair holds cargo: which Location are we in (a main-thread
        ; call, so not every tick outdoors)
        Location curLoc = player.GetCurrentLocation()
        if curLoc
            lair = DPLC:Plugin.LairWithLootInLocation(curLoc)
        endif
    endif
    if lair == ""
        return
    endif
    ObjectReference chest = DPLC:WorldData.NodeRef(ctl, lair)
    if !chest || !chest.Is3DLoaded()
        return  ; wait until the cell is actually loaded
    endif

    Form[] items = DPLC:WorldData.FormsOf(ctl, DPLC:Plugin.TakeLootItemIDs(lair))
    int[] counts = DPLC:Plugin.LastLootCounts()

    ObjectReference[] found = chest.FindAllReferencesWithKeyword(ctl.ActorTypeHuman, 3000.0)
    ObjectReference[] mutants = chest.FindAllReferencesWithKeyword(ctl.ActorTypeSuperMutant, 3000.0)
    int m = 0
    while m < mutants.Length
        found.Add(mutants[m])
        m += 1
    endwhile

    Actor[] residents = new Actor[0]
    int r = 0
    while r < found.Length
        Actor a = found[r] as Actor
        if a && !a.IsDead() && a.IsHostileToActor(player)
            residents.Add(a)
        endif
        r += 1
    endwhile

    int next = 0
    int i = 0
    while i < items.Length && i < counts.Length
        Form item = items[i]
        int left = counts[i]
        if item && left > 0
            bool wearable = (item as Weapon) || (item as Armor)
            while wearable && left > 0 && residents.Length > 0 && next < residents.Length * 2
                Actor who = residents[next % residents.Length]
                who.AddItem(item, 1, true)
                who.EquipItem(item, false, true)
                left -= 1
                next += 1
            endwhile
            if left > 0
                chest.AddItem(item, left, true)
            endif
        endif
        i += 1
    endwhile
    if residents.Length > 0
        DPLC:Events.Note("Minutemen equipment spotted in enemy hands. Recover it!")
    endif
EndFunction

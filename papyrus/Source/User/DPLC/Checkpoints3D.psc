Scriptname DPLC:Checkpoints3D Hidden
{Modular helper extracted from DPLC:Controller.}

Struct BuildDebit
    ObjectReference Bench
    Form Scrap
    int Count
EndStruct

Component Function CheckpointComponent(DPLC:Controller ctl, int aiID) global
    return Game.GetFormFromFile(aiID, "Fallout4.esm") as Component
EndFunction

int Function PooledCount(DPLC:Controller ctl, string[] asSuppliers, Component akPart) global
    int total = 0
    int i = 0
    while i < asSuppliers.Length
        ObjectReference bench = DPLC:WorldData.NodeRef(ctl, asSuppliers[i])
        if bench
            total += bench.GetComponentCount(akPart)
        endif
        i += 1
    endwhile
    return total
EndFunction

string Function CheckpointPayer(DPLC:Controller ctl, string asSite, int aiTier = -1) global
    int tier = aiTier
    if tier < 0
        tier = DPLC:Plugin.SiteTier(asSite)
    endif
    int[] parts = DPLC:Plugin.TierComponents(tier)
    int[] counts = DPLC:Plugin.TierCounts(tier)
    string[] suppliers = DPLC:Plugin.CheckpointSuppliers(asSite)
    if suppliers.Length == 0 || !DPLC:WorldData.NodeRef(ctl, suppliers[0])
        return ""
    endif
    int k = 0
    while k < parts.Length
        Component part = CheckpointComponent(ctl, parts[k])
        if !part || PooledCount(ctl, suppliers, part) < counts[k]
            return ""
        endif
        k += 1
    endwhile
    return suppliers[0]
EndFunction

; Record each workbench's contribution using the count before and after the engine call.
bool Function TakePooled(ObjectReference[] akBenches, Component akPart, Form akScrap, int aiCount, BuildDebit[] akDebits) global
    int need = aiCount
    int i = 0
    while i < akBenches.Length && need > 0 && akDebits.Length < 128
        ObjectReference bench = akBenches[i]
        int before = bench.GetComponentCount(akPart)
        int take = before
        if take > need
            take = need
        endif
        if take > 0
            bench.RemoveComponents(akPart, take, true)
            int removed = before - bench.GetComponentCount(akPart)
            if removed > take
                removed = take
            endif
            if removed > 0
                BuildDebit debit = new BuildDebit
                debit.Bench = bench
                debit.Scrap = akScrap
                debit.Count = removed
                akDebits.Add(debit)
                need -= removed
            endif
        endif
        i += 1
    endwhile
    return need == 0
EndFunction

Function RefundBuildDebits(BuildDebit[] akDebits) global
    int i = 0
    while i < akDebits.Length
        BuildDebit debit = akDebits[i]
        debit.Bench.AddItem(debit.Scrap, debit.Count, true)
        i += 1
    endwhile
EndFunction

string Function MaterialsText(DPLC:Controller ctl, int aiTier) global
    int[] parts = DPLC:Plugin.TierComponents(aiTier)
    int[] counts = DPLC:Plugin.TierCounts(aiTier)
    string text = ""
    int k = 0
    while k < parts.Length
        Component part = CheckpointComponent(ctl, parts[k])
        if k > 0
            text += ", "
        endif
        if part
            text += part.GetName() + " " + counts[k]
        endif
        k += 1
    endwhile
    return text
EndFunction

int Function SendBuildConvoy(DPLC:Controller ctl, string asSite, string asPayer, bool abAutomatic, int aiTier = -1) global
    int ticket = DPLC:Plugin.BeginCheckpointPayment()
    if ticket == 0
        return 0
    endif
    int id = PayAndDispatchBuild(ctl, asSite, asPayer, abAutomatic, aiTier)
    DPLC:Plugin.EndCheckpointPayment(ticket)
    return id
EndFunction

int Function PayAndDispatchBuild(DPLC:Controller ctl, string asSite, string asPayer, bool abAutomatic, int aiTier) global
    int tier = aiTier
    if tier < 0
        tier = DPLC:Plugin.SiteTier(asSite)
    endif
    Actor player = DPLC:WorldData.Me(ctl)
    if tier < 0 || !player || !DPLC:WorldData.NodeRef(ctl, asPayer) || DPLC:Plugin.BuildRefusal(asPayer, asSite) != 0
        return 0
    endif
    int[] parts = DPLC:Plugin.TierComponents(tier)
    int[] scraps = DPLC:Plugin.TierScraps(tier)
    int[] counts = DPLC:Plugin.TierCounts(tier)
    if parts.Length != scraps.Length || parts.Length != counts.Length
        return 0
    endif
    Form[] items = new Form[0]
    Component[] components = new Component[0]
    int k = 0
    while k < parts.Length
        Form scrap = Game.GetFormFromFile(scraps[k], "Fallout4.esm")
        Component part = CheckpointComponent(ctl, parts[k])
        if !scrap || !part || counts[k] <= 0
            DPLC:Plugin.NoteDiagnostic("Checkpoint payment: invalid material for " + asSite)
            return 0
        endif
        items.Add(scrap)
        components.Add(part)
        k += 1
    endwhile
    string[] suppliers = DPLC:Plugin.CheckpointSuppliers(asSite)
    ObjectReference[] benches = new ObjectReference[0]
    k = 0
    while k < suppliers.Length
        ObjectReference supplier = DPLC:WorldData.NodeRef(ctl, suppliers[k])
        if supplier
            benches.Add(supplier)
        endif
        k += 1
    endwhile
    BuildDebit[] debits = new BuildDebit[0]
    k = 0
    while k < components.Length
        if !TakePooled(benches, components[k], items[k], counts[k], debits)
            RefundBuildDebits(debits)
            DPLC:Plugin.NoteDiagnostic("Checkpoint payment: materials short for " + asSite)
            return 0
        endif
        k += 1
    endwhile
    float troops = DPLC:Plugin.TierTroops(tier) as float
    float bonus = DPLC:Plugin.RecruitBonus()
    float power = DPLC:Plugin.EscortPower(troops, 0.0, 0.0, 0.0, player.GetLevel(), bonus, 0.0)
    float morale = DPLC:Plugin.EscortMorale(troops, 0.0, 0.0, 0.0, bonus, 0.0)
    int id = DPLC:Plugin.DispatchBuild(asPayer, asSite, power, morale, items, counts, abAutomatic, tier)
    if id <= 0
        RefundBuildDebits(debits)
    endif
    return id
EndFunction

; The settlements near each site pay together. Seen 2026-11-21: a try over 9 sites took
; up to 8 s, each site reading the same workbenches' stores again: each workbench's count
; of a component is read once per try (benches, parts, counts kept side by side).
; Returns the paying settlement (first supplier) when payable, else "".
string Function PayableCached(DPLC:Controller ctl, string asSite, string[] akBenches, int[] akParts, int[] akCounts) global
    int tier = DPLC:Plugin.SiteTier(asSite)
    int[] parts = DPLC:Plugin.TierComponents(tier)
    int[] need = DPLC:Plugin.TierCounts(tier)
    string[] suppliers = DPLC:Plugin.CheckpointSuppliers(asSite)
    if suppliers.Length == 0 || !DPLC:WorldData.NodeRef(ctl, suppliers[0])
        return ""
    endif
    int k = 0
    while k < parts.Length
        int total = 0
        int s = 0
        while s < suppliers.Length && total < need[k]
            int at = -1
            int c = 0
            while c < akBenches.Length && at < 0
                if akBenches[c] == suppliers[s] && akParts[c] == parts[k]
                    at = c
                endif
                c += 1
            endwhile
            if at < 0
                int have = 0
                ObjectReference bench = DPLC:WorldData.NodeRef(ctl, suppliers[s])
                Component part = CheckpointComponent(ctl, parts[k])
                if bench && part
                    have = bench.GetComponentCount(part)
                endif
                if akBenches.Length < 120
                    akBenches.Add(suppliers[s])
                    akParts.Add(parts[k])
                    akCounts.Add(have)
                endif
                total += have
            else
                total += akCounts[at]
            endif
            s += 1
        endwhile
        if total < need[k]
            return ""
        endif
        k += 1
    endwhile
    return suppliers[0]
EndFunction

Function CheckAutoCheckpoint(DPLC:Controller ctl) global
    string[] sites = DPLC:Plugin.NextAutoCheckpoints()
    string[] benches = new string[0]
    int[] parts = new int[0]
    int[] counts = new int[0]
    int i = 0
    while i < sites.Length
        string payer = PayableCached(ctl, sites[i], benches, parts, counts)
        if payer != ""
            DPLC:Plugin.PerfMark("AutoCheckpointPayable")
            int id = SendBuildConvoy(ctl, sites[i], payer, true)
            DPLC:Plugin.PerfMark("AutoCheckpointSend")
            if id > 0
                DPLC:Events.Note("C.H.A.S.E.: convoy #" + id + " to build at " + DPLC:Plugin.NodeName(sites[i]) + ".")
                DPLC:Events.Note("Materials from " + DPLC:Plugin.NodeName(payer) + " and nearby.")
                return
            endif
        endif
        i += 1
    endwhile
    if sites.Length > 0
        DPLC:Plugin.NoteDiagnostic("Auto checkpoint: " + sites.Length + " sites, none paid for by nearby workbenches")
    endif
EndFunction

Function CheckCheckpointSet(DPLC:Controller ctl) global
    Actor player = DPLC:WorldData.Me(ctl)
    bool outdoors = ctl.PTickOutdoors
    float[] ranges = DPLC:Plugin.CheckpointSetRanges()
    if ctl.PSetNode != ""
        float[] at = DPLC:Plugin.NodePosition(ctl.PSetNode)
        bool far = !outdoors || at.Length < 3 || DPLC:WorldData.PlayerDist(ctl, at[0], at[1]) > ranges[1]
        if !far && ctl.PSetFaction != "" && SetSoldiersDead(ctl)
            ; Ours only if we killed some of them (the player, his companions, our men);
            ; killed by others (creatures, another gang), it is overrun: a wreck.
            if ctl.PSetKilledByUs > 0 && DPLC:Plugin.PostClearedByPlayer(ctl.PSetNode)
                ClearCheckpointSet(ctl, true)  ; ours now: our set goes up, their dead stay for now
                return
            elseif ctl.PSetKilledByUs == 0 && DPLC:Plugin.PostOverrunInGame(ctl.PSetNode)
                ClearCheckpointSet(ctl, true)
                return
            endif
        endif
        if !far && DPLC:Plugin.CheckpointStage(ctl.PSetNode) == ctl.PSetStage && DPLC:Plugin.CheckpointFaction(ctl.PSetNode) == ctl.PSetFaction
            Actor[] guards = ctl.PSetSoldiers  ; read once (each ctl.X is a call)
            if ctl.PSetFaction == "" && guards != None && guards.Length > 0
                float now = Utility.GetCurrentRealTime()
                float lastFlare = ctl.PLastPostFlareTime
                if lastFlare < -50.0 || now < lastFlare || now - lastFlare >= 45.0
                    ; Seen 2026-11-27: 110-130 ms every tick while our post stood: IsDead and
                    ; IsInCombat of each man, a frame each, every tick until a flare went up.
                    ; All of them in one DLL call now: [flags, distance] a man.
                    float[] gf = DPLC:Plugin.GroupFlags(guards, None)
                    int fs = 0
                    while fs < guards.Length && fs * 2 < gf.Length
                        ; fighting (16), not dead (1), not gone (2)
                        if Math.LogicalAnd(gf[fs * 2] as int, 19) == 16
                            Actor g0 = guards[fs]
                            ctl.PLastPostFlareTime = now
                            DPLC:DistantFX.FireDistressFlare(ctl, g0.GetPositionX(), g0.GetPositionY(), g0.GetPositionZ())
                            fs = guards.Length
                        endif
                        fs += 1
                    endwhile
                endif
            endif
            return
        endif
        ClearCheckpointSet(ctl, !far)
    endif
    if outdoors
        string node = DPLC:Plugin.NearestCheckpoint(ctl.PTickX, ctl.PTickY, ranges[0])
        if node != ""
            SpawnCheckpointSet(ctl, node)
        endif
    endif
EndFunction

; The set's cursor brought into the Commonwealth (once per set, when first needed).
bool Function ReadyCursor(DPLC:Controller ctl) global
    ctl.PSetCursor = DPLC:WorldData.SetMarker(ctl, ctl.PSetCursor)
    return ctl.PSetCursor != None
EndFunction

; One of the post's men, placed: tracked for despawn, and for an enemy post watched for
; who kills him.
Function AddSetSoldier(DPLC:Controller ctl, Actor akMan, string asOwner) global
    ctl.PSetRefs.Add(akMan)
    ctl.PSetSoldiers.Add(akMan)
    if asOwner != ""
        ctl.RegisterForRemoteEvent(akMan, "OnDeath")  ; who killed them: ours to take only if we did
    endif
EndFunction

; abMan false: a piece, set on the real ground at its own spot (DPLC:Ground).
Function MoveCursor(DPLC:Controller ctl, float afX, float afY, float afZ, bool abMan = true) global
    ctl.PSetCursor.SetPosition(afX, afY, afZ)
    if DPLC:Ground.Settle(ctl.PSetCursor, abMan)
        return
    endif
    ; the ground not known here (a bridge deck): the navmesh, keeping the planned x, y
    float dx = ctl.PSetCursor.GetPositionX() - afX
    float dy = ctl.PSetCursor.GetPositionY() - afY
    if dx * dx + dy * dy > 96.0 * 96.0
        ctl.PSetCursor.SetPosition(afX, afY, ctl.PSetCursor.GetPositionZ())
    endif
EndFunction

Function SpawnCheckpointSet(DPLC:Controller ctl, string asNode) global
    int stage = DPLC:Plugin.CheckpointStage(asNode)
    if stage == 0
        return
    endif
    ctl.PSetAnchor = DPLC:WorldData.SetMarker(ctl, ctl.PSetAnchor)
    if !ctl.PSetAnchor
        return
    endif
    ; The cursor (set one by one: pieces without the ground data, men or the Brahmin when
    ; they cannot be placed in one call) is brought into the Commonwealth only when needed.
    bool cursorReady = false
    int tier = DPLC:Plugin.CheckpointTierAt(asNode)
    string owner = DPLC:Plugin.CheckpointFaction(asNode)  ; "" ours
    ; The DLL finds the asphalt and the clear ground from what is loaded around the node.
    float[] plan = DPLC:Plugin.PlanCheckpointSet(asNode, tier, stage == 1)
    if plan.Length < 8
        return
    endif
    int[] formIds = DPLC:Plugin.PlanCheckpointSetForms(asNode, tier, stage == 1)
    float z = plan[2]
    ctl.PSetAnchor.SetPosition(plan[0], plan[1], z)
    int pieces = plan[5] as int
    int spots = plan[6] as int
    ; 2026-11-24: with the whole map's ground (world.bin) each piece comes with its own
    ; height and lean on the real ground; without it, settled one by one as before
    bool grounded = plan[7] > 0.5
    int first = 8  ; where the guard/Brahmin spots start (pieces are read via CheckpointSetPiece)
    ctl.PSetRefs = new ObjectReference[0]
    ctl.PSetSoldiers = new Actor[0]
    ObjectReference[] watchPosts = new ObjectReference[0]  ; the guard post and tower: someone stands watch there
    int skipped = 0
    bool batchDone = false
    ; a creatures' nest across the road (2026-12-05): no barricades, its own things and its
    ; creatures only
    bool nest = owner != "" && DPLC:Plugin.CheckpointIsNest(owner)
    if nest
        pieces = 0
        batchDone = true
    endif
    if grounded && !nest
        int[] spawned = DPLC:Plugin.SpawnCheckpointBatch(ctl.PCampLightsOn)
        if spawned && spawned.Length > 0
            int lim = spawned.Length
            if pieces < lim
                lim = pieces
            endif
            int okCount = 0
            int s = 0
            while s < lim
                if spawned[s] != 0
                    okCount += 1
                endif
                s += 1
            endwhile
            if okCount > 0
                batchDone = true
                int b = 0
                while b < lim
                    int formId = 0
                    if formIds && b < formIds.Length
                        formId = formIds[b]
                    endif
                    if spawned[b] != 0
                        ObjectReference piece = Game.GetForm(spawned[b]) as ObjectReference
                        if piece
                            if ctl.PSetRefs.Length < 128
                                ctl.PSetRefs.Add(piece)
                            endif
                            if (formId == 0x001A90C4 || formId == 0x000192E0 || formId == 0x0005DD9B) && watchPosts.Length < 128  ; WorkshopGuardPostFurniture, WorkshopGuardTowerFurniture, NPCStandingInvGuardPost
                                watchPosts.Add(piece)
                            endif
                        endif
                    elseif formId != 0
                        skipped += 1
                    endif
                    b += 1
                endwhile
            endif
        endif
    endif
    if !batchDone
        int i = 0
        while i < pieces
            float[] pc = DPLC:Plugin.CheckpointSetPiece(i)
            int formId = 0
            if i < formIds.Length
                formId = formIds[i]
            endif
            Form base = Game.GetFormFromFile(formId, "Fallout4.esm")
            if base && pc.Length >= 8 && pc[0] > 0.5
                ObjectReference piece = None
                if grounded
                    piece = ctl.PSetAnchor.PlaceAtMe(base, 1, false, true, true)  ; out of sight until set
                    if piece
                        DPLC:Plugin.PlaceRefTransform(piece, pc[1], pc[2], pc[5], pc[6], pc[7], pc[3])
                        if ctl.PCampLightsOn || !DPLC:Plugin.IsCampLightForm(formId)
                            piece.EnableNoWait()
                        endif
                    endif
                elseif cursorReady || ReadyCursor(ctl)
                    cursorReady = true
                    MoveCursor(ctl, pc[1], pc[2], z, false)
                    ctl.PSetCursor.SetPosition(ctl.PSetCursor.GetPositionX(), ctl.PSetCursor.GetPositionY(), ctl.PSetCursor.GetPositionZ() + pc[5])
                    piece = ctl.PSetCursor.PlaceAtMe(base, 1, false, false, true)
                    if piece
                        piece.SetAngle(0.0, 0.0, pc[3])
                        if !ctl.PCampLightsOn && DPLC:Plugin.IsCampLightForm(formId)
                            piece.DisableNoWait()
                        endif
                    endif
                endif
                if piece
                    ctl.PSetRefs.Add(piece)
                    if formId == 0x001A90C4 || formId == 0x000192E0 || formId == 0x0005DD9B  ; WorkshopGuardPostFurniture, WorkshopGuardTowerFurniture, NPCStandingInvGuardPost
                        watchPosts.Add(piece)
                    endif
                endif
            elseif base
                skipped += 1
            endif
            i += 1
        endwhile
    endif
    if stage != 3  ; a mothballed post stands empty
        ActorBase soldier = Game.GetFormFromFile(DPLC:Plugin.CheckpointSoldier(owner), "Fallout4.esm") as ActorBase
        int troops = DPLC:Plugin.CheckpointTroopsAt(asNode)
        int guardSpots = spots - 1  ; the last spot is the Brahmin's
        if guardSpots < 1
            guardSpots = 1
        endif
        int k = 0
        ; Seen 2026-11-27: 2.0 s of script time to set a post up, most of it the men: each
        ; one moved the cursor, settled it (RefSpot, SetPosition, navmesh, RefSpot), placed
        ; him and turned him, some eight frames a man. All of them (up to 30) in one DLL call
        ; now, on the real ground and facing the road; only those off the known ground are
        ; settled on the navmesh after. One by one as before when the call cannot place them.
        if soldier && troops > 0 && spots > 0
            int batch = troops
            if batch > 30
                batch = 30
            endif
            float[] quads = new float[0]
            int q = 0
            while q < batch
                int qs = q % guardSpots
                quads.Add(plan[first + qs * 2])
                quads.Add(plan[first + qs * 2 + 1])
                quads.Add(z)
                quads.Add(plan[3])
                q += 1
            endwhile
            ; DPLC:Ground.SpawnMen tries the DLL's batch first; one by one it puts every spot
            ; on the navmesh in one call and a man costs two waits (2026-12-06: the cursor way
            ; below, moved and settled for each man, some seven waits a man, 1.3-1.7 s a post)
            Actor[] placedMen = DPLC:Ground.SpawnMen(soldier, quads, ctl.PSetAnchor)
            int g = 0
            while g < placedMen.Length
                if placedMen[g]
                    placedMen[g].SetAngle(0.0, 0.0, plan[3])  ; facing the road
                    AddSetSoldier(ctl, placedMen[g], owner)
                endif
                g += 1
            endwhile
            if placedMen.Length > 0
                k = batch  ; the rest (more than 30) one by one below
            endif
        endif
        while soldier && k < troops && spots > 0 && (cursorReady || ReadyCursor(ctl))
            cursorReady = true
            int s = k % guardSpots
            MoveCursor(ctl, plan[first + s * 2], plan[first + s * 2 + 1], z)
            Actor man = ctl.PSetCursor.PlaceActorAtMe(soldier)
            if man
                man.SetAngle(0.0, 0.0, plan[3])
                AddSetSoldier(ctl, man, owner)
            endif
            k += 1
        endwhile
        if owner == "" && ctl.PSetSoldiers.Length > 0
            Actor[] gone = DPLC:AmbientWorld3D.AssignNamedSoldiers(ctl.PSetSoldiers, -1, asNode, 0, 2)
            int g = 0
            while g < gone.Length  ; the named one stands in their place in the set's refs too
                int at = ctl.PSetRefs.Find(gone[g])
                if at >= 0
                    ctl.PSetRefs.Remove(at)
                endif
                g += 1
            endwhile
            g = 0
            while g < ctl.PSetSoldiers.Length
                if ctl.PSetSoldiers[g] && ctl.PSetRefs.Find(ctl.PSetSoldiers[g]) < 0
                    ctl.PSetRefs.Add(ctl.PSetSoldiers[g])
                endif
                g += 1
            endwhile
        endif
        ; Someone always on watch (2026-11-22): a set with no guard post or tower gets an
        ; invisible place to stand watch at the first guard spot, facing the road.
        if watchPosts.Length == 0 && ctl.PSetSoldiers.Length > 0 && spots > 1 && !nest
            float wx = plan[first]
            float wy = plan[first + 1]
            ; its height from the ground data when known (as Ground.Settle would find it from
            ; the anchor's height): placed and turned in two frames, not six
            float wz = -1000000.0
            float wg = DPLC:Plugin.GroundAt(wx, wy, z)
            if wg > -999998.0 && Math.Abs(wg - z) <= 600.0
                wz = wg
            endif
            ObjectReference post = DPLC:Watch.PlaceWatchPost(ctl, ctl.PSetAnchor, wx, wy, DPLC:Watch.HeadingOf(plan[0] - wx, plan[1] - wy), wz)
            if post
                ctl.PSetRefs.Add(post)
                watchPosts.Add(post)
            endif
        endif
        ; they live round the post (sit, cook, smoke, sleep at night), one or two on watch
        DPLC:Watch.Settle(ctl, ctl.PSetAnchor, ctl.PSetSoldiers, watchPosts)
        if stage == 1 && ctl.LvlBrahmin && spots > 0
            float bx = plan[first + (spots - 1) * 2]
            float by = plan[first + (spots - 1) * 2 + 1]
            Actor brahmin = None
            float[] bq = new float[4]
            bq[0] = bx
            bq[1] = by
            bq[2] = z
            bq[3] = plan[3]
            int[] bgot = DPLC:Plugin.SpawnActorsBatch(ctl.LvlBrahmin, bq, true)
            if bgot.Length >= 2 && bgot[0] != 0
                brahmin = Game.GetForm(bgot[0]) as Actor
                if brahmin && bgot[1] == 0
                    DPLC:Ground.Settle(brahmin)
                endif
            endif
            if !brahmin && (cursorReady || ReadyCursor(ctl))
                cursorReady = true
                MoveCursor(ctl, bx, by, z)
                brahmin = ctl.PSetCursor.PlaceActorAtMe(ctl.LvlBrahmin)
            endif
            if brahmin
                ctl.PSetRefs.Add(brahmin)
            endif
        endif
    endif
    if owner != "" && stage == 2
        DressPost(ctl, owner, plan[0], plan[1], z, plan[3])
    endif
    if tier >= 1 && stage == 2 && !nest
        DPLC:AmbientWorld3D.StringCampPowerWires(ctl.PSetRefs)
    endif
    ctl.PSetNode = asNode
    ctl.PSetStage = stage
    ctl.PSetFaction = owner
    ctl.PSetKilledByUs = 0
    ; The post's ground is its owner's: others hostile standing there (the place's
    ; creatures, another gang) are found dead as it comes up.
    Actor[] others = DPLC:SettlementWar.ActorsOf(ctl, DPLC:Plugin.PostGroundFoes(plan[0], plan[1], ctl.POST_GROUND, owner))
    if others.Length > 0
        DPLC:SettlementWar.KillAll(ctl, others)
    endif
    string ownerText = owner
    if ownerText == ""
        ownerText = "ours"
    endif
    DPLC:Plugin.NoteDiagnostic("Checkpoint set at " + asNode + " (" + ownerText + "): stage " + stage + ", tier " + tier + ", " + ctl.PSetRefs.Length + " refs (" + skipped + " left out), heading " + plan[3] + ", mirrored " + plan[4] + ", road spot " + (plan[0] as int) + ", " + (plan[1] as int) + ", " + (z as int))
EndFunction

; A faction's own things round its post, by its lore (balance.json checkpointFactions
; "dressing": super mutants' meat bags, the Brotherhood's searchlights, a nest's broken eggs):
; to each side of the road beyond the line, on the real ground, never on water, in one DLL
; call; tracked with the set.
Function DressPost(DPLC:Controller ctl, string asFaction, float afX, float afY, float afZ, float afHeading) global
    int[] kinds = DPLC:Plugin.CheckpointDressing(asFaction)
    if kinds.Length == 0
        return
    endif
    int[] forms = new int[0]
    float[] xyzh = new float[0]
    int n = 4 + kinds.Length
    if n > 8
        n = 8
    endif
    int i = 0
    while i < n
        float side = 1.0
        if i % 2 == 1
            side = -1.0
        endif
        float across = side * Utility.RandomFloat(520.0, 820.0)  ; off the road, beyond the line
        float along = Utility.RandomFloat(-450.0, 450.0)
        ; the road's heading: along = (sin h, cos h), across = (cos h, -sin h)
        float x = afX + along * Math.Sin(afHeading) + across * Math.Cos(afHeading)
        float y = afY + along * Math.Cos(afHeading) - across * Math.Sin(afHeading)
        forms.Add(kinds[i % kinds.Length])
        xyzh.Add(x)
        xyzh.Add(y)
        xyzh.Add(afZ + 200.0)
        xyzh.Add(Utility.RandomFloat(0.0, 360.0))
        i += 1
    endwhile
    int[] ids = DPLC:Plugin.SpawnGroundedBatch(forms, xyzh)
    int k = 0
    while k < ids.Length
        if ids[k] != 0
            ObjectReference piece = Game.GetForm(ids[k]) as ObjectReference
            if piece && ctl.PSetRefs.Length < 128
                ctl.PSetRefs.Add(piece)
            endif
        endif
        k += 1
    endwhile
EndFunction

Function ClearCheckpointSet(DPLC:Controller ctl, bool abKeepDead = false) global
    if ctl.PSetRefs
        int i = 0
        while i < ctl.PSetRefs.Length
            Actor body = ctl.PSetRefs[i] as Actor
            if abKeepDead && body && body.IsDead()
                DPLC:MoraleAndCrowd.Sandbox(ctl, body, false)
                if !ctl.PSetCorpses  ; None until the first body is kept
                    ctl.PSetCorpses = new Actor[0]
                endif
                ctl.PSetCorpses.Add(body)
            elseif ctl.PSetRefs[i]
                if body
                    if !body.IsDead()
                        DPLC:Plugin.UnregisterSoldier3D(body)
                    endif
                    DPLC:MoraleAndCrowd.Sandbox(ctl, body, false)  ; out of the collection, or it stays in the save
                endif
                ctl.PSetRefs[i].DisableNoWait()
                ctl.PSetRefs[i].Delete()
            endif
            i += 1
        endwhile
    endif
    if !abKeepDead && ctl.PSetCorpses
        int k = 0
        while k < ctl.PSetCorpses.Length
            if ctl.PSetCorpses[k]
                ctl.PSetCorpses[k].Delete()  ; gone once the player has left
            endif
            k += 1
        endwhile
        ctl.PSetCorpses = new Actor[0]
    endif
    ctl.PSetRefs = new ObjectReference[0]
    ctl.PSetSoldiers = new Actor[0]
    ctl.PSetNode = ""
    ctl.PSetStage = 0
    ctl.PSetFaction = ""
    DPLC:Watch.Prune(ctl)  ; its watch posts off the registry (the anchor is used again)
EndFunction

; One of an enemy post's soldiers died (Controller's OnDeath): by us?
Function SetSoldierDied(DPLC:Controller ctl, Actor akDead, Actor akKiller) global
    if !akKiller || !ctl.PSetSoldiers || ctl.PSetSoldiers.Find(akDead) < 0
        return
    endif
    Faction ours = Game.GetFormFromFile(ctl.MINUTEMEN_FACTION, "Fallout4.esm") as Faction
    if akKiller == DPLC:WorldData.Me(ctl) || akKiller.IsPlayerTeammate() || (ours && akKiller.IsInFaction(ours))
        ctl.PSetKilledByUs += 1
    endif
EndFunction

bool Function SetSoldiersDead(DPLC:Controller ctl) global
    Actor[] men = ctl.PSetSoldiers  ; read once (each ctl.X is a call)
    if men == None || men.Length == 0
        return false
    endif
    ; all of them in one DLL call (an IsDead each waited for a frame): [flags, distance] a man
    float[] gf = DPLC:Plugin.GroupFlags(men, None)
    int i = 0
    while i < men.Length
        if men[i] && (i * 2 >= gf.Length || Math.LogicalAnd(gf[i * 2] as int, 3) == 0)  ; not dead (1), not gone (2)
            return false
        endif
        i += 1
    endwhile
    return true
EndFunction

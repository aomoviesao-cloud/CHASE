Scriptname DPLC:CommandWindow Hidden
{Modular helper extracted from DPLC:Controller.}

Function WindowSetup(DPLC:Controller ctl) global
    if !UI.IsMenuRegistered(ctl.WINDOW_MENU)
        UI:MenuData data = new UI:MenuData
        ; Seen in game 2026-11-13: with F4SE's default flags (0x801849D) only a cursor
        ; showed and the window never ran: they include custom rendering (bit 15, how
        ; the Pip-Boy draws to its own screen) and assign-cursor-to-renderer (bit 16).
        ; A plain 2D menu now: pauses the game, cursor, menu controls, modal, no pause
        ; menu over it, cursor updates (1 + 4 + 8 + 16 + 128 + 1024).
        ; 2026-12-05: + renders offscreen targets (4096): the game's UI 3D renderers (the
        ; Places page's 3D view) are drawn only while such a menu is open.
        data.menuFlags = 0x149D
        data.extendedFlags = 2  ; F4SE: gamepad check; not the inherited colour (1): SetColor tints it once
        UI.RegisterCustomMenu(ctl.WINDOW_MENU, ctl.WINDOW_MENU, "root1", data)
    endif
    ctl.PPadKeysOn = true
    PadKeys(ctl, false)  ; never left listening to the controller after a load
    ctl.RegisterForExternalEvent("DPLC_Menu", "OnDplcMenu")
    ctl.RegisterForExternalEvent("DPLC_MenuError", "OnDplcMenuError")
    if ctl.PWindowKey > 0
        ctl.UnregisterForKey(ctl.PWindowKey)
    endif
    ctl.PWindowKey = DPLC:Plugin.MenuKey()
    if ctl.PWindowKey > 0
        ctl.RegisterForKey(ctl.PWindowKey)
    endif
EndFunction

Function PadKeys(DPLC:Controller ctl, bool abOn) global
    if abOn == ctl.PPadKeysOn
        return
    endif
    ctl.PPadKeysOn = abOn
    int k = ctl.PAD_FIRST
    while k <= ctl.PAD_LAST
        if abOn
            ctl.RegisterForKey(k)
        else
            ctl.UnregisterForKey(k)
        endif
        k += 1
    endwhile
EndFunction

Function HandleKeyDown(DPLC:Controller ctl, int aiKeyCode) global
    if aiKeyCode >= ctl.PAD_FIRST && aiKeyCode <= ctl.PAD_LAST
        if UI.IsMenuOpen(ctl.WINDOW_MENU)
            Var[] args = new Var[1]
            args[0] = aiKeyCode as float
            UI.Invoke(ctl.WINDOW_MENU, "root1.Pad", args)
        else
            PadKeys(ctl, false)
        endif
        return
    endif
    if aiKeyCode != ctl.PWindowKey || ctl.PWindowKey <= 0
        return
    endif
    if UI.IsMenuOpen(ctl.WINDOW_MENU)
        CloseWindow(ctl)
    elseif !Utility.IsInMenuMode()
        OpenWindow(ctl, ctl.PWindowScreen)
    endif
EndFunction

bool Function GameMenuUp(DPLC:Controller ctl) global
    return UI.IsMenuOpen("PipboyMenu") || UI.IsMenuOpen("TerminalMenu") || UI.IsMenuOpen("TerminalHolotapeMenu")
EndFunction

Function OpenWindow(DPLC:Controller ctl, int aiScreen) global
    ctl.PWindowScreen = aiScreen
    ctl.PWindowNote = ""
    if !UI.IsMenuRegistered(ctl.WINDOW_MENU)
        WindowSetup(ctl)
    endif
    if GameMenuUp(ctl)
        ctl.PWindowWanted = true
        ctl.PWindowPolls = 0
        ctl.StartTimer(0.5, ctl.WINDOW_TIMER)
        Debug.Notification("C.H.A.S.E.: the command window opens when you put the Pip-Boy away.")
        return
    endif
    ctl.PWindowWanted = false
    ctl.PWindowReady = false
    UI.OpenMenu(ctl.WINDOW_MENU)
    ; Seen 2026-11-13: the window showed only a cursor and the check never came (timers
    ; stop while a menu is up). WaitMenuMode counts in menus too; the window's "ready"
    ; (OnDplcMenu) can come in meanwhile.
    ; Seen 2026-11-13 later: the window drew but its "ready" never came. Papyrus now
    ; also asks the window itself (root1.alive) and fills it either way; whether
    ; F4SE's object is there (clicks need it) goes to DPLC.log.
    float waited = 0.0
    while !ctl.PWindowReady && waited < ctl.WINDOW_WAIT
        Utility.WaitMenuMode(0.1)  ; 0.5 until 2026-11-15 (the window sat empty for it)
        waited += 0.1
        if !ctl.PWindowReady && UI.IsMenuOpen(ctl.WINDOW_MENU) && (UI.Get(ctl.WINDOW_MENU, "root1.alive") as bool)
            DPLC:Plugin.NoteDiagnostic("Command window up (asked), f4se seen: " + (UI.Get(ctl.WINDOW_MENU, "root1.f4seSeen") as bool))
            WindowReadyNow(ctl)
        endif
    endwhile
    if !ctl.PWindowReady
        WindowFailed(ctl)
        return
    endif
    ; Without F4SE's object in the window its clicks never come as events: read them
    ; from the window instead while it stays open.
    ; Seen in game 2026-11-14: only the last click was read every 0.2 s, so two at
    ; once (Enter on a row and the Send button) lost one. The window queues them;
    ; each is taken off (root1.PopClick) and handled, then the page is drawn once.
    if !(UI.Get(ctl.WINDOW_MENU, "root1.f4seSeen") as bool)
        DPLC:Plugin.NoteDiagnostic("Command window: reading clicks from the window")
        while UI.IsMenuOpen(ctl.WINDOW_MENU)
            Utility.WaitMenuMode(0.1)
            ; the window may close between the check and the read: None then (not a click)
            int code = 0
            var head = UI.Get(ctl.WINDOW_MENU, "root1.clickHead")
            if head
                code = head as int
            endif
            bool draw = false
            bool closed = false
            while code > 0 && !closed
                UI.Invoke(ctl.WINDOW_MENU, "root1.PopClick")
                int r = HandleClick(ctl, code / 1000 - 10, code % 1000 - 1)
                if r == 2
                    closed = true
                else
                    draw = draw || r == 1
                    head = UI.Get(ctl.WINDOW_MENU, "root1.clickHead")
                    code = 0
                    if head
                        code = head as int
                    endif
                endif
            endwhile
            if draw && !closed && UI.IsMenuOpen(ctl.WINDOW_MENU)
                WindowRender(ctl)
            endif
        endwhile
        if ctl.PMarkerPending
            DPLC:HolotapeUI.MarkOrderTarget(ctl)
        endif
        DPLC:SettlementWar.FlushPendingPopups(ctl)
    endif
EndFunction

Function WindowReadyNow(DPLC:Controller ctl) global
    ctl.PWindowReady = true
    PadKeys(ctl, true)
    Var[] color = new Var[1]
    color[0] = DPLC:Plugin.HudColor() as float  ; the player's HUD colour, like the Pip-Boy
    UI.Invoke(ctl.WINDOW_MENU, "root1.SetColor", color)
    ; what the player switched last time: the window is made anew each time, and its first
    ; page is to be drawn right
    int options = 0
    if ctl.PWindowEasy
        options += 1
    endif
    if ctl.PWindowKeyShut
        options += 2
    endif
    Var[] opt = new Var[1]
    opt[0] = options as float
    UI.Invoke(ctl.WINDOW_MENU, "root1.SetOptions", opt)
    WindowRender(ctl)
EndFunction

Function WindowToast(DPLC:Controller ctl, string asText) global
    if asText == "" || !UI.IsMenuOpen(ctl.WINDOW_MENU)
        return
    endif
    Var[] args = new Var[1]
    args[0] = asText
    UI.Invoke(ctl.WINDOW_MENU, "root1.Toast", args)
EndFunction

Function OnDplcMenuError(DPLC:Controller ctl, string asError) global  ; the window's own error at start (F4SE external event)
    DPLC:Plugin.NoteDiagnostic("Command window error: " + asError)
EndFunction

Function WindowFailed(DPLC:Controller ctl) global
    DPLC:Plugin.NoteDiagnostic("Command window did not load; message boxes instead")
    UI.CloseMenu(ctl.WINDOW_MENU)
    if ctl.PWindowScreen == ctl.WINDOW_POSTS && ctl.PHoloPageNow == 0 && ctl.PHoloItemNow == 4
        DPLC:HolotapeUI.HoloRunBoxes(ctl, ctl.PHoloPageNow, ctl.PHoloItemNow)  ; Post where I stand, by message boxes
    elseif ctl.PWindowScreen == ctl.WINDOW_BATTLES
        DPLC:HolotapeUI.HoloBattlePage(ctl, 0)
    else
        DPLC:HolotapeUI.ShowOrder(ctl)
    endif
    ctl.PHoloPageNow = -1
EndFunction

Function CloseWindow(DPLC:Controller ctl) global
    ctl.PWindowReady = false
    PadKeys(ctl, false)
    UI.CloseMenu(ctl.WINDOW_MENU)
    if ctl.PMarkerPending
        DPLC:HolotapeUI.MarkOrderTarget(ctl)
    endif
    DPLC:SettlementWar.FlushPendingPopups(ctl)
EndFunction

Function WindowTimer(DPLC:Controller ctl, int aiTimerID) global
    if aiTimerID == ctl.WINDOW_TIMER && ctl.PWindowWanted
        ctl.PWindowPolls += 1
        if !GameMenuUp(ctl)
            OpenWindow(ctl, ctl.PWindowScreen)
        elseif ctl.PWindowPolls < 240  ; two minutes
            ctl.StartTimer(0.5, ctl.WINDOW_TIMER)
        else
            ctl.PWindowWanted = false
        endif
    endif
EndFunction

Function OnDplcMenu(DPLC:Controller ctl, float afList, float afIndex) global  ; F4SE external event (a function: new events need a native script)
    if HandleClick(ctl, afList as int, afIndex as int) == 1
        WindowRender(ctl)
    endif
EndFunction

int Function HandleClick(DPLC:Controller ctl, int aiList, int aiIndex) global
    if aiList == -1  ; sent again every few frames until the window is filled
        if !ctl.PWindowReady
            DPLC:Plugin.NoteDiagnostic("Command window ready")
            WindowReadyNow(ctl)
        endif
        return 0
    elseif aiList == -2
        CloseWindow(ctl)
        return 2
    elseif aiList == -3  ; a tab
        if aiIndex >= 0 && aiIndex < ctl.WINDOW_TABS && aiIndex != ctl.PWindowScreen
            ctl.PWindowScreen = aiIndex
            ctl.PWindowNote = ""
            return 1
        endif
        return 0
    elseif aiList == -4  ; the window's options switched (1 = easy reading on, 2 = the map's key shut)
        bool easy = aiIndex % 2 == 1
        ctl.PWindowKeyShut = aiIndex >= 2
        if easy != ctl.PWindowEasy
            ctl.PWindowEasy = easy
            return 1
        endif
        return 0
    elseif aiList == ctl.PLAN_PICK_LIST && ctl.PWindowScreen == ctl.WINDOW_PLACES  ; a spot picked on a place's plan
        DPLC:PlacesPage.PlanPick(ctl, aiIndex)
        return 1
    elseif aiList == ctl.PLAN_PICK_LIST + 1 && ctl.PWindowScreen == ctl.WINDOW_PLACES  ; a door: its room open in 3D
        DPLC:PlacesPage.DoorOpened(ctl, aiIndex)
        return 1
    elseif aiList == 15  ; local site card opened in SWF: clear stale marker selection without redraw
        ctl.PMapSelLayer = -1
        ctl.PMapSelIndex = -1
        ctl.PMapActionKind = ""
        ctl.PMapActionTarget = ""
        return 0
    elseif aiList >= 10  ; a sector or marker picked on the map
        MapPick(ctl, aiList - 10, aiIndex)
    elseif aiList == 0 && ctl.PWindowScreen == ctl.WINDOW_MAP
        if MapButton(ctl, aiIndex)
            if UI.IsMenuOpen(ctl.WINDOW_MENU)
                return 0  ; nothing to redraw (zoom)
            endif
            return 2
        endif
    elseif aiList == 0
        if WindowButton(ctl, aiIndex)
            return 2  ; closed
        endif
    else
        WindowRow(ctl, aiList, aiIndex)
    endif
    return 1
EndFunction

Var Function Rows(DPLC:Controller ctl, string[] asRows) global
    if !asRows
        return Utility.VarArrayToVar(new Var[0])  ; a native that gave none
    endif
    int rows = asRows.Length
    if rows > 128  ; no longer array can be made: better the first ones than none
        DPLC:Plugin.NoteDiagnostic("Command window: " + rows + " rows, only 128 shown")
        rows = 128
    endif
    Var[] v = new Var[rows]
    int k = 0
    while k < rows
        v[k] = asRows[k]
        k += 1
    endwhile
    return Utility.VarArrayToVar(v)
EndFunction

Function WindowShow(DPLC:Controller ctl, string asTitle, string asInfo, string asT1, string[] a1, int s1, string asT2, string[] a2, int s2, string asT3, string[] a3, int s3, string[] asButtons) global
    Var[] args = new Var[12]
    args[0] = asTitle
    args[1] = asInfo
    args[2] = asT1
    args[3] = Rows(ctl, a1)
    args[4] = s1 as float
    args[5] = asT2
    args[6] = Rows(ctl, a2)
    args[7] = s2 as float
    args[8] = asT3
    args[9] = Rows(ctl, a3)
    args[10] = s3 as float
    args[11] = Rows(ctl, asButtons)
    UI.Invoke(ctl.WINDOW_MENU, "root1.Show", args)
EndFunction

Function WindowRender(DPLC:Controller ctl) global
    DPLC:WorldData.ReadPlayerSpot(ctl)  ; targets nearest first
    int screen = ctl.PWindowScreen
    if screen < 0 || screen >= ctl.WINDOW_TABS
        screen = ctl.WINDOW_ORDER
        ctl.PWindowScreen = screen
    endif
    ; the tabs (2026-11-21: every holotape menu has its page here)
    string[] tabs = new string[11]
    tabs[0] = "Orders"
    tabs[1] = "Battles"
    tabs[2] = "Map"
    tabs[3] = "Garrisons"
    tabs[4] = "Posts"
    tabs[5] = "Command"
    tabs[6] = "Reports"
    tabs[7] = "Agents"
    tabs[8] = "Relief"
    tabs[9] = "Soldiers"
    tabs[10] = "Places"
    Var[] args = new Var[2]
    args[0] = Rows(ctl, tabs)
    args[1] = screen as float
    UI.Invoke(ctl.WINDOW_MENU, "root1.SetTabs", args)
    if screen == ctl.WINDOW_BATTLES
        RenderBattles(ctl)
    elseif screen == ctl.WINDOW_MAP
        RenderMap(ctl)
    elseif screen == ctl.WINDOW_GARRISONS
        DPLC:WindowPages.RenderGarrisons(ctl)
    elseif screen == ctl.WINDOW_POSTS
        DPLC:WindowPages.RenderPosts(ctl)
    elseif screen == ctl.WINDOW_COMMAND
        DPLC:WindowPages.RenderCommand(ctl)
    elseif screen == ctl.WINDOW_REPORTS
        DPLC:WindowPages.RenderReports(ctl)
    elseif screen == ctl.WINDOW_AGENTS
        DPLC:Agents.RenderAgents(ctl)
    elseif screen == ctl.WINDOW_RELIEF
        DPLC:Agents.RenderRelief(ctl)
    elseif screen == ctl.WINDOW_SOLDIERS
        DPLC:Soldiers.Render(ctl)
    elseif screen == ctl.WINDOW_PLACES
        DPLC:PlacesPage.Render(ctl)
    else
        RenderOrder(ctl)
    endif
EndFunction

string[] Function OrderKindNames(DPLC:Controller ctl) global
    string[] k = new string[5]
    k[0] = "Assault"
    k[1] = "Raid"
    k[2] = "Liberate"
    k[3] = "Enemy post"
    k[4] = "Feint"
    return k
EndFunction

Function RenderOrder(DPLC:Controller ctl) global
    DPLC:HolotapeUI.RefreshOrderTargets(ctl)
    ; the names in one call each (seen in game 2026-11-14: a call per name made every
    ; click lag)
    string[] targets = new string[0]
    if ctl.POrderTargetIds && ctl.POrderTargetIds.Length > 0
        int mode = 0
        if ctl.POrderKind == ctl.ORDER_POST
            mode = 2
        elseif DPLC:HolotapeUI.OrderOnNode(ctl)
            mode = 1
        endif
        targets = DPLC:Plugin.TargetNames(mode, ctl.POrderTargetIds)
    endif
    int[] planIds = DPLC:Plugin.OrderPlans(ctl.POrderKind)
    string[] plans = DPLC:Plugin.PlanNames(planIds)
    int pick = -1
    if targets.Length > 0
        pick = ctl.POrderIndex
    endif
    string[] b = new string[0]
    b.Add("Q|L2|Troops -5")
    b.Add("E|R2|Troops +5")
    b.Add("R|L3|All troops")
    b.Add("C|R3|Commander")
    b.Add("Enter|X|Send order")
    b.Add("X|Select|Clear marker")
    b.Add("H|Y|Our agent: strike / hide")
    b.Add("Tab|B|Close")
    string title = "C.H.A.S.E. Orders"
    WindowShow(ctl, title, OrderInfo(ctl), "Order", OrderKindNames(ctl), ctl.POrderKind, "Target", targets, pick, "Plan", plans, planIds.Find(ctl.POrderPlan), b)
EndFunction

string Function OrderInfo(DPLC:Controller ctl) global
    string target = DPLC:HolotapeUI.OrderTarget(ctl)
    string text = ""
    if target == ""
        if ctl.POrderKind == ctl.ORDER_LIBERATE
            text = "No settlement is occupied.\n"
        elseif ctl.POrderKind == ctl.ORDER_POST
            text = "No enemy post to attack.\n"
        else
            text = "No enemy sector to attack.\n"
        endif
    else
        text = DPLC:HolotapeUI.OrderKindName(ctl, ctl.POrderKind) + ": " + DPLC:HolotapeUI.OrderTargetName(ctl, target) + "\n"
    endif
    text += "\nPlan: " + DPLC:Plugin.PlanName(ctl.POrderPlan) + "\n" + DPLC:Plugin.PlanBlurb(ctl.POrderPlan) + "\n"
    if ctl.POrderPlan == ctl.PLAN_BARRAGE
        string guns = DPLC:Plugin.GunsLine(ctl.POrderKind, target)
        if guns == ""
            guns = "Guns: none until the Castle's guns are restored."
        endif
        text += guns + "\n"
        if target != "" && DPLC:Plugin.EffectiveOrderPlan(ctl.POrderKind, target, ctl.POrderPlan) != ctl.POrderPlan
            text += "(So it is fought as " + DPLC:Plugin.PlanName(DPLC:Plugin.EffectiveOrderPlan(ctl.POrderKind, target, ctl.POrderPlan)) + ")\n"
        endif
    endif
    text += "\nTroops: " + (DPLC:HolotapeUI.OrderTroopCount(ctl) as int) + " Minutemen\nReserve: " + (DPLC:Plugin.Manpower() as int) + "\n"
    if DPLC:Plugin.Synths() >= 1.0
        text += "Synths: " + (DPLC:Plugin.Synths() as int) + " (cap " + (DPLC:Plugin.MaxOrderSynths() as int) + ", teleport cd " + (DPLC:Plugin.SynthTeleportCooldown() as int) + " h)\n"
    endif
    text += "Commander: " + DPLC:HolotapeUI.CommanderName(ctl) + "\n"
    string officers = DPLC:Plugin.OrderPickNames()
    if officers == ""
        officers = "the best free men (pick them in the Soldiers tab)"
    endif
    text += "Named soldiers: " + officers + "\n"
    ; our agent in the sector picked: shown here to choose (2026-11-22)
    if target != "" && !DPLC:HolotapeUI.OrderOnNode(ctl)
        int row = DPLC:Plugin.SpyJobRowIn(target)
        if row >= 0
            string how = "turns on them when we attack"
            if DPLC:Plugin.SpyHiddenIn(target)
                how = "stays hidden when we attack"
            endif
            text += "Our agent there: " + DPLC:Plugin.SpyJobName(row) + ", " + how + " (H to change)\n"
        endif
    endif
    if target != ""
        float[] tPos
        if DPLC:HolotapeUI.OrderOnNode(ctl)
            tPos = DPLC:Plugin.NodePosition(target)
        else
            tPos = DPLC:HolotapeUI.ZoneTargetPoint(ctl, DPLC:Plugin.FindZone(target))
        endif
        if tPos.Length >= 2 && DPLC:Plugin.EnemyCastleCovers(tPos[0], tPos[1])
            text += "\nWARNING: Enemy guns at The Castle cover this target!\n"
        endif
        string problem = DPLC:Plugin.OrderProblem(ctl.POrderKind, target, DPLC:HolotapeUI.OrderTroopCount(ctl), 0.0, ctl.POrderPlan)
        float chance = DPLC:Plugin.ForecastOrder(ctl.POrderKind, target, DPLC:HolotapeUI.OrderTroopCount(ctl), 0.0, ctl.POrderPlan)
        if problem != ""
            text += "\nCANNOT SEND: " + problem
        elseif chance < 0.0
            text += "\nRefused: no troops, or it is already under way."
        else
            text += "\nWin chance: " + ((chance * 100.0) as int) + "%"
            if chance < ctl.LOW_CHANCE
                text += "\nLikely to fail."
            endif
            text += DPLC:HolotapeUI.RaidHint(ctl, target)
        endif
    endif
    if ctl.PWindowNote != ""
        text += "\n\n" + ctl.PWindowNote
    endif
    return text
EndFunction

Function SetOrderKind(DPLC:Controller ctl, int aiKind) global
    ctl.POrderKind = aiKind
    ctl.POrderTargetIds = DPLC:Plugin.OrderTargets(aiKind, ctl.PMapX, ctl.PMapY)
    ctl.POrderIndex = 0
    int[] plans = DPLC:Plugin.OrderPlans(aiKind)
    if plans.Length > 0 && plans.Find(ctl.POrderPlan) < 0
        ctl.POrderPlan = plans[0]  ; the old plan does not suit this kind of order
    endif
    DPLC:HolotapeUI.MarkOrderTarget(ctl)
EndFunction

Function RenderBattles(DPLC:Controller ctl) global
    int[] ids = DPLC:Plugin.BattleIds()
    string[] rows = new string[0]
    string listTitle = "Battle"
    string info = ""
    int pick = -1
    if ids.Length == 0
        listTitle = "On the march"
        int[] marches = DPLC:Plugin.MarchIds()
        int m = 0
        while m < marches.Length && m < 20
            rows.Add(DPLC:Plugin.MarchLine(marches[m]))
            m += 1
        endwhile
        info = "No battle under way."
        ; attacks on our sectors are no battle of ours until fought: listed so they are seen
        string[] attacks = DPLC:Plugin.ZoneAttackLines()
        int a = 0
        while a < attacks.Length
            if a == 0
                info = ""
            endif
            info += attacks[a] + "\n"
            a += 1
        endwhile
        if marches.Length > 0
            info += "\nArmies on the march are listed. Each fights when it arrives; be there to lead it."
        endif
    else
        int battle = DPLC:HolotapeUI.OrderBattle(ctl)
        pick = ctl.POrderBattleIndex
        int i = 0
        while i < ids.Length
            rows.Add("#" + ids[i] + " " + BattlePlaceName(ctl, ids[i]))
            i += 1
        endwhile
        info = BattlePlaceName(ctl, battle) + "\n" + DPLC:Plugin.BattleLine(battle) + "\n"
        string last = DPLC:Plugin.BattleNote(battle)
        if last != ""
            info += "\nLast hour: " + last + "\n"
        endif
        float relief = DPLC:Plugin.ReliefOnWay(battle)
        if relief >= 1.0
            info += "Enemy help on its way: " + (relief as int) + " men\n"
        endif
        float[] def = DPLC:Plugin.BattleDefense(battle)
        if def.Length >= 5 && def[0] > 0.5
            ; they came at us: how we defend (2026-11-22), picked by the commander there
            if ctl.POrderBattlePlan < 0 || ctl.POrderBattlePlan > 5
                ctl.POrderBattlePlan = def[1] as int
            endif
            info += "\nWe defend: " + DPLC:Plugin.OurDefenseName(def[1] as int) + "\nNew: " + DPLC:Plugin.OurDefenseName(ctl.POrderBattlePlan) + "\n" + DefenseBlurb(ctl.POrderBattlePlan) + "\n"
        else
            info += "\nNew plan: " + DPLC:Plugin.PlanName(ctl.POrderBattlePlan) + "\n" + DPLC:Plugin.PlanBlurb(ctl.POrderBattlePlan) + "\n"
        endif
        info += "\nCommander: " + DPLC:HolotapeUI.CommanderName(ctl) + "\nReserve: " + (DPLC:Plugin.Manpower() as int) + " Minutemen"
    endif
    if ctl.PWindowNote != ""
        info += "\n\n" + ctl.PWindowNote
    endif
    string[] plans = new string[0]
    string planTitle = ""
    bool defending = false
    if ids.Length > 0
        float[] dd = DPLC:Plugin.BattleDefense(DPLC:HolotapeUI.OrderBattle(ctl))
        defending = dd.Length >= 5 && dd[0] > 0.5
    endif
    int p = 0
    if defending
        while p < 6
            plans.Add(DPLC:Plugin.OurDefenseName(p))
            p += 1
        endwhile
        planTitle = "How we defend"
    else
        while p < ctl.PLAN_COUNT
            plans.Add(DPLC:Plugin.PlanName(p))
            p += 1
        endwhile
        if ids.Length > 0
            planTitle = "New plan"
        endif
    endif
    string[] b = new string[0]
    b.Add("Enter|X|Send plan")
    b.Add("E|R2|Reinforce +5")
    b.Add("C|R3|Commander")
    b.Add("R|Select|Retreat")
    b.Add("Tab|B|Close")
    string[] empty = new string[0]
    string title = "C.H.A.S.E. Battles"
    WindowShow(ctl, title, info, listTitle, rows, pick, planTitle, plans, ctl.POrderBattlePlan, "", empty, -1, b)
EndFunction

string Function DefenseBlurb(int aiPlan) global
    if aiPlan == 1
        return "Dig in: harder to break, we hold on longer. Shells and hunger hurt dug-in men."
    elseif aiPlan == 2
        return "Wait for them where they come: the first hour hurts them. Only when we were warned."
    elseif aiPlan == 3
        return "Give ground, then hold an inner line: they gain early, then pay for it."
    elseif aiPlan == 4
        return "Go out to meet them: their nerve suffers. Strong against a siege, weak into a trap."
    elseif aiPlan == 5
        return "Every man for himself: weaker, and our men break early."
    endif
    return "Stand and fight where we are."
EndFunction

string Function BattlePlaceName(DPLC:Controller ctl, int aiBattle) global
    string place = DPLC:Plugin.BattlePlace(aiBattle)
    if place != ""
        return DPLC:Plugin.NodeName(place)
    endif
    return DPLC:Plugin.ZoneName(DPLC:Plugin.BattleZone(aiBattle))
EndFunction

Function WindowRow(DPLC:Controller ctl, int aiList, int aiIndex) global
    ctl.PWindowNote = ""
    if ctl.PWindowScreen >= ctl.WINDOW_GARRISONS
        DPLC:WindowPages.PagesRow(ctl, aiList, aiIndex)
        return
    endif
    if ctl.PWindowScreen == ctl.WINDOW_BATTLES
        int[] ids = DPLC:Plugin.BattleIds()
        if aiList == 1 && aiIndex >= 0 && aiIndex < ids.Length
            ctl.POrderBattleIndex = aiIndex
            float[] info = DPLC:Plugin.BattlePlanInfo(ids[aiIndex])
            float[] def = DPLC:Plugin.BattleDefense(ids[aiIndex])
            if def.Length >= 5 && def[0] > 0.5
                ctl.POrderBattlePlan = def[1] as int  ; how we defend it now
            elseif info.Length >= 1
                ctl.POrderBattlePlan = info[0] as int  ; start from the plan it uses now
            endif
            DPLC:HolotapeUI.MarkBattle(ctl, ids[aiIndex])
        elseif aiList == 2 && aiIndex >= 0 && aiIndex < ctl.PLAN_COUNT
            ctl.POrderBattlePlan = aiIndex
        endif
        return
    endif
    if aiList == 1 && aiIndex >= 0 && aiIndex <= ctl.ORDER_DIVERSION
        SetOrderKind(ctl, aiIndex)
    elseif aiList == 2 && ctl.POrderTargetIds && aiIndex >= 0 && aiIndex < ctl.POrderTargetIds.Length
        ctl.POrderIndex = aiIndex
        DPLC:HolotapeUI.MarkOrderTarget(ctl)
    elseif aiList == 3
        int[] plans = DPLC:Plugin.OrderPlans(ctl.POrderKind)
        if aiIndex >= 0 && aiIndex < plans.Length
            ctl.POrderPlan = plans[aiIndex]
        endif
    endif
EndFunction

bool Function WindowButton(DPLC:Controller ctl, int aiIndex) global
    ctl.PWindowNote = ""
    if ctl.PWindowScreen >= ctl.WINDOW_GARRISONS
        return DPLC:WindowPages.PagesButton(ctl, aiIndex)
    endif
    if ctl.PWindowScreen == ctl.WINDOW_BATTLES
        int battle = DPLC:HolotapeUI.OrderBattle(ctl)
        if aiIndex == 0
            float[] def = DPLC:Plugin.BattleDefense(battle)
            if def.Length >= 5 && def[0] > 0.5
                if DPLC:Plugin.SetOurDefense(battle, ctl.POrderBattlePlan)
                    ctl.PWindowNote = "We defend: " + DPLC:Plugin.OurDefenseName(ctl.POrderBattlePlan) + "."
                else
                    ctl.PWindowNote = "That battle is over."
                endif
            else
                ctl.PWindowNote = DPLC:Battle3D.SendBattlePlan(ctl, battle, ctl.POrderBattlePlan)
            endif
            WindowToast(ctl, ctl.PWindowNote)
        elseif aiIndex == 1
            if battle > 0
                ctl.PWindowNote = DPLC:Battle3D.SendReinforcements(ctl, battle)
                WindowToast(ctl, ctl.PWindowNote)
            endif
        elseif aiIndex == 2
            DPLC:HolotapeUI.HoloNextCommander(ctl)
        elseif aiIndex == 3
            ctl.PWindowNote = DPLC:Battle3D.SendRetreat(ctl, battle)
            WindowToast(ctl, ctl.PWindowNote)
        else
            CloseWindow(ctl)
            return true
        endif
        return false
    endif
    if aiIndex == 0
        DPLC:HolotapeUI.HoloStepTroops(ctl, -5)
    elseif aiIndex == 1
        DPLC:HolotapeUI.HoloStepTroops(ctl, 5)
    elseif aiIndex == 2
        ctl.POrderTroops = -2
    elseif aiIndex == 3
        DPLC:HolotapeUI.HoloNextCommander(ctl)
    elseif aiIndex == 4
        ctl.PWindowNote = WindowSend(ctl)
        WindowToast(ctl, ctl.PWindowNote)  ; seen 2026-11-14: hard to tell whether it went
    elseif aiIndex == 5
        DPLC:HolotapeUI.HoloClearMarker(ctl)
        ctl.PWindowNote = "Target marker cleared."
    elseif aiIndex == 6
        ctl.PWindowNote = OrderAgentToggle(ctl)
        WindowToast(ctl, ctl.PWindowNote)
    else
        CloseWindow(ctl)
        return true
    endif
    return false
EndFunction

Function RenderMap(DPLC:Controller ctl) global
    float renderStart = Utility.GetCurrentRealTime()
    float sinceScan = renderStart - ctl.PLastMarkerScan
    if sinceScan > 60.0 || sinceScan < 0.0
        ; our camps first, here, but only until they were read once since the load (seen
        ; 2026-11-15: the first open showed no You and What Army 2 camp; 2026-11-20:
        ; reading them on every open cost ~500 ms); after that the thread keeps them
        if !DPLC:Plugin.FootholdsRead()
            DPLC:WorldData.ScanFootholds(ctl)
        endif
        DPLC:WorldData.ScanMapMarkers(ctl)  ; places found or lost since (a thread of its own, drawn again when done)
    endif
    string info = DPLC:Plugin.MapSummary()
    string sel = ""
    ctl.PMapActionKind = ""
    ctl.PMapActionTarget = ""
    if ctl.PMapSelLayer >= 0
        string card = DPLC:Plugin.MapInfo(ctl.PMapSelLayer, ctl.PMapSelIndex)
        if card == ""
            ctl.PMapSelLayer = -1  ; it is gone (the battle ended, the army arrived)
        else
            info = card
            sel = ctl.PMapSelLayer + ":" + ctl.PMapSelIndex
            string[] acts = DPLC:Plugin.MapAction(ctl.PMapSelLayer, ctl.PMapSelIndex)
            if acts.Length >= 2
                ctl.PMapActionKind = acts[0]
                ctl.PMapActionTarget = acts[1]
            endif
        endif
    endif
    if ctl.PWindowNote != ""
        info += "\n\n" + ctl.PWindowNote
    endif
    string[] b = new string[0]
    b.Add("Q|L2|Zoom out")
    b.Add("E|R2|Zoom in")
    b.Add("C|R3|Centre on me")
    string act = MapActionLabel(ctl)
    if act != ""
        b.Add("Enter|X|" + act)
    endif
    b.Add("Tab|B|Close")
    Var[] args = new Var[16]
    args[0] = "C.H.A.S.E. War Map"
    args[1] = info
    args[2] = Rows(ctl, DPLC:Plugin.MapData(0))
    args[3] = Rows(ctl, DPLC:Plugin.MapData(1))
    args[4] = Rows(ctl, DPLC:Plugin.MapData(2))
    args[5] = Rows(ctl, DPLC:Plugin.MapData(3))
    args[6] = Rows(ctl, DPLC:Plugin.MapData(4))
    args[7] = Rows(ctl, b)
    args[8] = ctl.PMapX
    args[9] = ctl.PMapY
    args[10] = sel
    string[] provinces = DPLC:Plugin.MapProvinces()
    args[11] = Rows(ctl, provinces)
    args[12] = Rows(ctl, DPLC:Plugin.MapSites())  ; the game's places, with their Pip-Boy icons
    args[13] = Rows(ctl, DPLC:Plugin.MapLines())  ; march arrows, watch rings
    args[14] = Rows(ctl, DPLC:Plugin.MapDanger())  ; how dangerous each cell is: every road on the map coloured by it
    args[15] = Rows(ctl, DPLC:Plugin.MapProvincesBefore())  ; the ground as last seen: the change is played back
    float gathered = Utility.GetCurrentRealTime() - renderStart
    UI.Invoke(ctl.WINDOW_MENU, "root1.ShowMap", args)
    Var[] marks = new Var[1]  ; places of ours being put back together (2026-12-04)
    marks[0] = DPLC:Plugin.MapRestoreMarks()
    UI.Invoke(ctl.WINDOW_MENU, "root1.SetRestoreMarks", marks)
    ; where the time goes (seen 2026-11-15: slow to open, stutters): logged when slow
    int showMs = UI.Get(ctl.WINDOW_MENU, "root1.mapShowMs") as int
    int lightMs = UI.Get(ctl.WINDOW_MENU, "root1.mapLightMs") as int
    if gathered >= 0.2 || showMs >= 200 || lightMs >= 40
        DPLC:Plugin.NoteDiagnostic("War map timing: Papyrus " + ((gathered * 1000.0) as int) + " ms, window " + showMs + " ms (markers " + (UI.Get(ctl.WINDOW_MENU, "root1.mapMarksMs") as int) + ", full drawing " + (UI.Get(ctl.WINDOW_MENU, "root1.mapRedrawMs") as int) + "), slowest drawing while dragged " + lightMs + " ms")
    endif
    ; how the page drew (numbers: seen in game 2026-11-14, strings made at run time in
    ; the window read back as None)
    int drawn = UI.Get(ctl.WINDOW_MENU, "root1.mapState") as int
    int coloured = UI.Get(ctl.WINDOW_MENU, "root1.mapRegions") as int
    string source = "state " + drawn + " (picture " + (UI.Get(ctl.WINDOW_MENU, "root1.mapPicW") as int) + " wide from path " + (UI.Get(ctl.WINDOW_MENU, "root1.mapTry") as int) + ", " + (UI.Get(ctl.WINDOW_MENU, "root1.mapBad") as int) + " bad points), provinces " + provinces.Length + " lines, " + coloured + " coloured (" + (UI.Get(ctl.WINDOW_MENU, "root1.mapParseMs") as int) + " ms; places " + (UI.Get(ctl.WINDOW_MENU, "root1.mapStatPlaces") as int) + ", outlines " + (UI.Get(ctl.WINDOW_MENU, "root1.mapStatRings") as int) + ", holes " + (UI.Get(ctl.WINDOW_MENU, "root1.mapStatHoles") as int) + ", tiny " + (UI.Get(ctl.WINDOW_MENU, "root1.mapStatTiny") as int) + ", strips " + (UI.Get(ctl.WINDOW_MENU, "root1.mapStrips") as int) + ", first outline " + (UI.Get(ctl.WINDOW_MENU, "root1.mapDiagLen") as int) + " numbers area " + (UI.Get(ctl.WINDOW_MENU, "root1.mapDiagArea") as int) + " box " + (UI.Get(ctl.WINDOW_MENU, "root1.mapDiagW") as int) + "x" + (UI.Get(ctl.WINDOW_MENU, "root1.mapDiagH") as int) + " at " + (UI.Get(ctl.WINDOW_MENU, "root1.mapDiagX") as int) + "," + (UI.Get(ctl.WINDOW_MENU, "root1.mapDiagY") as int) + " (tenths), chains " + (UI.Get(ctl.WINDOW_MENU, "root1.mapStatChains") as int) + "), " + (UI.Get(ctl.WINDOW_MENU, "root1.mapStatSites") as int) + " places shown, markers " + (UI.Get(ctl.WINDOW_MENU, "root1.iconSource") as string)
    if source != ctl.PMapLoggedSource
        ctl.PMapLoggedSource = source
        DPLC:Plugin.NoteDiagnostic("War map: " + source)
    endif
EndFunction

string Function MapActionLabel(DPLC:Controller ctl) global
    if ctl.PMapActionKind == "assault"
        return "Attack here"
    elseif ctl.PMapActionKind == "hold"
        return "Send men to hold it"
    elseif ctl.PMapActionKind == "liberate"
        return "Liberate"
    elseif ctl.PMapActionKind == "post"
        return "Take the post"
    elseif ctl.PMapActionKind == "battle"
        return "Open the battle"
    elseif ctl.PMapActionKind == "breakout"
        return "Break out"
    endif
    return ""
EndFunction

Function MapPick(DPLC:Controller ctl, int aiLayer, int aiIndex) global
    ctl.PWindowNote = ""
    if aiLayer == ctl.PMapSelLayer && aiIndex == ctl.PMapSelIndex
        ctl.PMapSelLayer = -1  ; picked again: let go
        return
    endif
    ctl.PMapSelLayer = aiLayer
    ctl.PMapSelIndex = aiIndex
EndFunction

bool Function MapButton(DPLC:Controller ctl, int aiIndex) global
    ctl.PWindowNote = ""
    int shift = 0
    if MapActionLabel(ctl) != ""
        shift = 1
    endif
    if aiIndex == 0 || aiIndex == 1
        Var[] z = new Var[1]
        z[0] = (aiIndex * 2 - 1) as float  ; -1 out, +1 in
        UI.Invoke(ctl.WINDOW_MENU, "root1.MapZoom", z)
        return true
    elseif aiIndex == 2
        UI.Invoke(ctl.WINDOW_MENU, "root1.MapCentre")
        return true
    elseif shift == 1 && aiIndex == 3
        MapOrder(ctl)
    else
        CloseWindow(ctl)
        return true
    endif
    return false
EndFunction

Function MapOrder(DPLC:Controller ctl) global
    if ctl.PMapActionKind == "breakout"  ; our men cut off: the General's call
        if DPLC:Plugin.BreakOut(ctl.PMapActionTarget)
            ctl.PWindowNote = "The men are breaking out. About half will make it home."
            ctl.PMapSelLayer = -1
        else
            ctl.PWindowNote = "They cannot break out now: a fight is on there."
        endif
        return
    endif
    if ctl.PMapActionKind == "battle"
        int[] ids = DPLC:Plugin.BattleIds()
        int i = ids.Find(ctl.PMapActionTarget as int)
        if i >= 0
            ctl.POrderBattleIndex = i
            float[] info = DPLC:Plugin.BattlePlanInfo(ids[i])
            if info.Length >= 1
                ctl.POrderBattlePlan = info[0] as int
            endif
            DPLC:HolotapeUI.MarkBattle(ctl, ids[i])
        endif
        ctl.PWindowScreen = ctl.WINDOW_BATTLES
        return
    endif
    int kind = ctl.ORDER_ASSAULT
    if ctl.PMapActionKind == "liberate"
        kind = ctl.ORDER_LIBERATE
    elseif ctl.PMapActionKind == "post"
        kind = ctl.ORDER_POST
    endif
    SetOrderKind(ctl, kind)
    int t = ctl.POrderTargetIds.Find(ctl.PMapActionTarget)
    if t >= 0
        ctl.POrderIndex = t
        DPLC:HolotapeUI.MarkOrderTarget(ctl)
    endif
    if ctl.PMapActionKind == "hold"
        ctl.PWindowNote = "Nobody holds it: the men walk in without a fight."
    endif
    ctl.PWindowScreen = ctl.WINDOW_ORDER
EndFunction

; Strike / stay hidden for our agent in the sector the order is for.
string Function OrderAgentToggle(DPLC:Controller ctl) global
    string target = DPLC:HolotapeUI.OrderTarget(ctl)
    int row = -1
    if target != "" && !DPLC:HolotapeUI.OrderOnNode(ctl)
        row = DPLC:Plugin.SpyJobRowIn(target)
    endif
    if row < 0
        return "No agent of ours in that sector."
    endif
    int now = DPLC:Plugin.ToggleSpyHidden(row)
    if now < 0
        return "That agent is not in an enemy sector."
    endif
    if now == 1
        return DPLC:Plugin.SpyJobName(row) + " stays hidden when we attack."
    endif
    return DPLC:Plugin.SpyJobName(row) + " turns on them when we attack."
EndFunction

string Function WindowSend(DPLC:Controller ctl) global
    string target = DPLC:HolotapeUI.OrderTarget(ctl)
    if target == ""
        return "No target."
    endif
    float troops = DPLC:HolotapeUI.OrderTroopCount(ctl)
    string problem = DPLC:Plugin.OrderProblem(ctl.POrderKind, target, troops, 0.0, ctl.POrderPlan)
    if problem != ""
        return "Cannot send: " + problem
    endif
    if DPLC:Plugin.ForecastOrder(ctl.POrderKind, target, troops, 0.0, ctl.POrderPlan) < 0.0
        return "Refused: no troops to send, or it is already under way."
    endif
    int id = DPLC:Plugin.StartMarch(ctl.POrderKind, target, troops, 0.0, ctl.POrderPlan)
    if id == -999999
        return DPLC:HolotapeUI.OrderTargetName(ctl, target) + ": nobody holds it. " + (troops as int) + " Minutemen take it without a fight."
    elseif id == 0
        return "Order refused."
    endif
    DPLC:HolotapeUI.MarkOrderTarget(ctl)
    DPLC:HolotapeUI.RefreshOrderObjective(ctl)
    if id > 0
        float hours = DPLC:Plugin.MarchHoursLeft(id)
        string dark = ""
        if ctl.POrderPlan == ctl.PLAN_NIGHT && !DPLC:Battle3D.IsNight(ctl, hours)
            dark = " They lie low there until dark (20:00)."
        endif
        return "SENT: army #" + id + " (" + (troops as int) + " Minutemen) marches on " + DPLC:HolotapeUI.OrderTargetName(ctl, target) + ". Arrives in about " + (Math.Ceiling(hours) as int) + " h." + dark + " Be there to lead it."
    endif
    return "SENT: battle #" + (-id) + " under way at " + DPLC:HolotapeUI.OrderTargetName(ctl, target) + " (" + DPLC:Plugin.PlanName(DPLC:Plugin.EffectiveOrderPlan(ctl.POrderKind, target, ctl.POrderPlan)) + ")."
EndFunction
